// Handle-based JSON C API implementation (ADR-12).
// Thread-free: uses a single-thread unit-preserving pump transport and ManualScheduler.
#include "gomo/c/gomo.h"

#include <chrono>
#include <cstdint>
#include <deque>
#include <exception>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "gomo/core/engine_port.hpp"
#include "gomo/detail/synchronization.hpp"
#include "gomo/engine/deadline_engine.hpp"
#include "gomo/engine/manual_scheduler.hpp"
#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/gomocup/gomocup_profile.hpp"
#include "gomo/json/schema.hpp"
#include "gomo/json/writer.hpp"
#include "gomo/parse/gomocup_parser.hpp"
#include "gomo/parse/line_parser.hpp"
#include "gomo/profile/loader.hpp"
#include "gomo/profile/profile.hpp"
#include "gomo/transport/transport.hpp"

namespace {

using namespace gomo;
using namespace gomo::json;

constexpr const char kInvalidHandleJson[] =
    R"({"schemaVersion":1,"ok":false,"code":"invalidHandle","message":"null engine handle"})";

constexpr const char kInternalErrorJson[] =
    R"({"schemaVersion":1,"ok":false,"code":"notReady","message":"internal error"})";

std::string& lastCreateErrorStorage() {
#if GOMO_HAS_THREADS
    thread_local std::string storage;
#else
    static std::string storage;
#endif
    return storage;
}

void setLastCreateError(std::string message) {
    lastCreateErrorStorage() =
        toJson(ApiResult{false, ResultCode::InvalidProfile, std::move(message)});
}

void clearLastCreateError() { lastCreateErrorStorage().clear(); }

bool hasNewline(std::string_view text) noexcept { return text.find_first_of("\r\n") != text.npos; }

std::string makeStopResultJson(StopResult result) {
    Writer w{128};
    w.beginObject();
    w.field("schemaVersion", static_cast<std::int64_t>(kSchemaVersion));
    const bool ok = result == StopResult::Sent;
    w.field("ok", ok);
    w.field("code", toString(ok ? ResultCode::Ok : ResultCode::Unsupported));
    w.field("result", toString(result));
    if (!ok) w.field("message", std::string_view{"engine does not support stop"});
    w.endObject();
    return std::move(w).take();
}

std::string makeStateJson(EngineState state) {
    Writer w{64};
    w.beginObject();
    w.field("schemaVersion", static_cast<std::int64_t>(kSchemaVersion));
    w.field("state", toString(state));
    w.endObject();
    return std::move(w).take();
}

std::string engineErrorMessage(EngineError error) {
    switch (error) {
    case EngineError::Unsupported: return "unsupported request";
    case EngineError::Busy: return "engine is busy";
    case EngineError::NotReady: return "engine is not ready";
    case EngineError::TransportFailed: return "transport write failed";
    }
    return "engine error";
}

// Single-thread Transport following the ADR-06 pump contract and ADR-07 unit-preserving writes:
// multi-line blocks reach the host as one '\n'-joined unit, and fed lines never re-enter the
// listener inside writeLine/writeLines.
class UnitPumpTransport final : public Transport {
  public:
    ~UnitPumpTransport() override { close(); }

    void setWriter(gomo_write_cb cb, void* userData) noexcept {
        writeCb_       = cb;
        writeUserData_ = userData;
    }

    std::expected<void, TransportError> start(TransportListener& listener) override {
        if (closed_) return std::unexpected(TransportError::Closed);
        if (started_) return std::unexpected(TransportError::AlreadyStarted);
        listener_ = &listener;
        started_  = true;
        return {};
    }

    std::expected<void, TransportError> writeLine(std::string_view line) override {
        if (closed_) return std::unexpected(TransportError::Closed);
        if (!started_) return std::unexpected(TransportError::NotStarted);
        if (hasNewline(line)) return std::unexpected(TransportError::InvalidLine);
        return emitUnit(std::string{line});
    }

    std::expected<void, TransportError> writeLines(
        std::span<const std::string_view> lines) override {
        if (closed_) return std::unexpected(TransportError::Closed);
        if (!started_) return std::unexpected(TransportError::NotStarted);
        if (lines.empty()) return {};
        std::size_t total = lines.size() - 1;
        for (std::string_view line : lines) {
            if (hasNewline(line)) return std::unexpected(TransportError::InvalidLine);
            total += line.size();
        }
        std::string joined;
        joined.reserve(total);
        for (std::size_t i = 0; i < lines.size(); ++i) {
            if (i > 0) joined.push_back('\n');
            joined.append(lines[i]);
        }
        return emitUnit(std::move(joined));
    }

    void close() override {
        if (closed_) return;
        closed_ = true;
        inQueue_.clear();
        notifyClosed(CloseReason::Requested);
    }

    void feed(std::string_view line) {
        if (closed_ || endQueued_) return;
        inQueue_.emplace_back(line);
    }

    void feedClosed(CloseReason reason) {
        if (closed_ || endQueued_) return;
        endQueued_ = true;
        endReason_ = reason;
    }

    std::size_t pump() {
        if (!started_ || pumping_ || writing_) return 0;
        BoolGuard   guard(pumping_);
        std::size_t counted = 0;
        while (!closed_ && !inQueue_.empty()) {
            std::string line = std::move(inQueue_.front());
            inQueue_.pop_front();
            ++counted;
            listener_->onLine(line);
        }
        if (!closed_ && endQueued_) {
            closed_ = true;
            notifyClosed(endReason_);
        }
        return counted;
    }

    [[nodiscard]] bool writing() const noexcept { return writing_; }

    bool popOutgoing(std::string& out) {
        if (outQueue_.empty()) return false;
        out = std::move(outQueue_.front());
        outQueue_.pop_front();
        return true;
    }

  private:
    struct BoolGuard {
        bool& flag;
        explicit BoolGuard(bool& f) noexcept : flag(f) { flag = true; }
        ~BoolGuard() { flag = false; }
    };

    std::expected<void, TransportError> emitUnit(std::string unit) {
        if (!writeCb_) {
            outQueue_.push_back(std::move(unit));
            return {};
        }
        gomo_write_cb cb = writeCb_;
        void*         ud = writeUserData_;
        BoolGuard     guard(writing_);
        const int     rc = cb(unit.c_str(), ud);
        if (rc != 0) return std::unexpected(TransportError::IoError);
        return {};
    }

    void notifyClosed(CloseReason reason) {
        if (!started_ || closedNotified_) return;
        closedNotified_ = true;
        listener_->onClosed(reason);
    }

    gomo_write_cb           writeCb_{nullptr};
    void*                   writeUserData_{nullptr};
    TransportListener*      listener_{nullptr};
    std::deque<std::string> inQueue_;
    std::deque<std::string> outQueue_;
    bool                    started_{false};
    bool                    closed_{false};
    bool                    closedNotified_{false};
    bool                    endQueued_{false};
    bool                    pumping_{false};
    bool                    writing_{false};
    CloseReason             endReason_{CloseReason::Eof};
};

// Built configuration extracted from profile text before constructing gomo_engine.
struct CompiledProfile {
    parse::LineParser          parser{};
    GomocupFrames              frames{};
    RequestEncoder             encoder{};
    encode::BlockRule          blocks{encode::gomocupBlocks()};
    Capabilities               capabilities{GomocupEngine::defaultCapabilities()};
    profile::OptionTable       options{};
    profile::FatalErrorMatcher fatalErrors{};
    WinratePerspective         winratePerspective{WinratePerspective::Unknown};
};

std::expected<CompiledProfile, std::string> compileProfile(const char* profileText) {
    CompiledProfile compiled;
    if (!profileText || *profileText == '\0') return compiled;

    profile::Profile profile;
    const auto       loaded = profile::load("profile", profileText, profile);
    if (!loaded.errors.empty()) return std::unexpected(loaded.errors.front().message());
    if (!loaded.unknown.empty()) {
        const auto& unk = loaded.unknown.front();
        return std::unexpected(unk.source.file + ":" + std::to_string(unk.source.line) +
                               ": unknown directive '" + unk.words.front().text + "'");
    }

    const auto dropped = dropGomocupTerminalShapes(profile);
    if (!dropped.empty()) return std::unexpected(dropped.front().message());

    auto userParser = gomocupProfileParser(profile);
    if (!userParser) return std::unexpected(std::move(userParser.error()));
    if (*userParser) {
        compiled.parser =
            parse::chainParsers(std::move(*userParser), parse::LineParser{parse::parseGomocupLine});
    }

    auto frames = gomocupProfileFrames(profile);
    if (!frames) return std::unexpected(std::move(frames.error()));
    compiled.frames = std::move(*frames);

    auto encoder = gomocupProfileRequestEncoder(profile);
    if (!encoder) return std::unexpected(std::move(encoder.error()));
    compiled.encoder = std::move(*encoder);

    auto fatalErrors = gomocupProfileFatalErrors(profile);
    if (!fatalErrors) return std::unexpected(std::move(fatalErrors.error()));
    compiled.fatalErrors = std::move(*fatalErrors);

    compiled.blocks             = gomocupProfileBlocks(profile);
    compiled.capabilities       = gomocupProfileCapabilities(profile);
    compiled.options            = std::move(profile.options);
    compiled.winratePerspective = profile.winratePerspective;
    return compiled;
}

}  // namespace

struct gomo_engine {
    class BridgeSink final : public EventSink {
      public:
        explicit BridgeSink(gomo_engine& owner) noexcept : owner_(owner) {}

        void onEvent(const SearchEvent& event) override {
            if (owner_.destroying_) return;
            std::string   json = toJson(event, owner_.winratePerspective_);
            gomo_event_cb cb   = owner_.sinkCb_;
            void*         ud   = owner_.sinkUserData_;
            if (cb) {
                cb(json.c_str(), ud);
            } else {
                owner_.eventQueue_.push_back(std::move(json));
            }
        }

      private:
        gomo_engine& owner_;
    };

    // DeadlineEngine forwards only resource limits. The single-thread handle supplies the
    // current flags when GomocupEngine synchronously encodes the request, before any writes.
    RequestEncoder withSearchFlags(RequestEncoder encoder) {
        if (!encoder) return {};
        return [this, encode = std::move(encoder)](const SearchRequest& request) {
            if (search_.multiPv == 1 && search_.minSecondMoveDistance == 0) return encode(request);
            auto flagged = request;
            search_.applyFlags(flagged);
            return encode(flagged);
        };
    }

    explicit gomo_engine(CompiledProfile&& cfg)
        : winratePerspective_(cfg.winratePerspective), sink_(*this), hasEncoder_(bool(cfg.encoder)),
          gomocup_(transport_, std::move(cfg.parser), withSearchFlags(std::move(cfg.encoder)),
                   std::move(cfg.frames), std::move(cfg.blocks), cfg.capabilities,
                   std::move(cfg.options), std::move(cfg.fatalErrors)),
          deadline_(gomocup_, DeadlineEngine::Options{}, scheduler_) {}

    // Close transport while both DeadlineEngine and GomocupEngine are still alive so an active
    // search finishes cleanly before DeadlineEngine::Relay is destroyed.
    ~gomo_engine() {
        destroying_ = true;
        transport_.close();
    }

    const char* store(std::string text) {
        lastReturn_ = std::move(text);
        return lastReturn_.c_str();
    }

    const char* okResult() { return store(toJson(ApiResult{true, ResultCode::Ok, {}})); }

    const char* errorResult(ResultCode code, std::string message) {
        return store(toJson(ApiResult{false, code, std::move(message)}));
    }

    const char* engineErrorResult(EngineError error, std::string message = {}) {
        if (message.empty()) message = engineErrorMessage(error);
        return errorResult(resultCodeFor(error), std::move(message));
    }

    WinratePerspective      winratePerspective_{WinratePerspective::Unknown};
    ManualScheduler         scheduler_;
    UnitPumpTransport       transport_;
    BridgeSink              sink_;
    const bool              hasEncoder_;
    SearchLimits            search_;
    GomocupEngine           gomocup_;
    DeadlineEngine          deadline_;
    gomo_event_cb           sinkCb_{nullptr};
    void*                   sinkUserData_{nullptr};
    std::deque<std::string> eventQueue_;
    std::string             lastReturn_;
    std::int64_t            lastTickMs_{0};
    bool                    destroying_{false};
};

extern "C" {

int gomo_schema_version(void) { return kSchemaVersion; }

gomo_engine* gomo_create(const char* profile_text) {
    try {
        auto compiled = compileProfile(profile_text);
        if (!compiled) {
            setLastCreateError(std::move(compiled.error()));
            return nullptr;
        }
        auto handle = std::make_unique<gomo_engine>(std::move(*compiled));
        if (const auto opened = handle->gomocup_.open(); !opened) {
            setLastCreateError("failed to open engine transport");
            return nullptr;
        }
        clearLastCreateError();
        return handle.release();
    } catch (const std::exception& e) {
        try {
            setLastCreateError(e.what());
        } catch (...) {}
        return nullptr;
    } catch (...) { return nullptr; }
}

const char* gomo_last_error(void) {
    try {
        const std::string& err = lastCreateErrorStorage();
        return err.empty() ? nullptr : err.c_str();
    } catch (...) { return nullptr; }
}

void gomo_destroy(gomo_engine* engine) {
    if (!engine) return;
    try {
        delete engine;
    } catch (...) {}
}

const char* gomo_set_writer(gomo_engine* engine, gomo_write_cb callback, void* user_data) {
    if (!engine) return kInvalidHandleJson;
    try {
        engine->transport_.setWriter(callback, user_data);
        return engine->okResult();
    } catch (const std::exception& e) {
        return engine->errorResult(ResultCode::NotReady, e.what());
    } catch (...) { return kInternalErrorJson; }
}

const char* gomo_poll_command(gomo_engine* engine) {
    if (!engine) return nullptr;
    try {
        std::string unit;
        if (!engine->transport_.popOutgoing(unit)) return nullptr;
        return engine->store(std::move(unit));
    } catch (...) { return nullptr; }
}

const char* gomo_set_sink(gomo_engine* engine, gomo_event_cb callback, void* user_data) {
    if (!engine) return kInvalidHandleJson;
    try {
        engine->sinkCb_       = callback;
        engine->sinkUserData_ = user_data;
        return engine->okResult();
    } catch (const std::exception& e) {
        return engine->errorResult(ResultCode::NotReady, e.what());
    } catch (...) { return kInternalErrorJson; }
}

const char* gomo_poll(gomo_engine* engine) {
    if (!engine) return nullptr;
    try {
        if (engine->eventQueue_.empty() && !engine->transport_.writing()) {
            engine->transport_.pump();
        }
        if (engine->eventQueue_.empty()) return nullptr;
        std::string event = std::move(engine->eventQueue_.front());
        engine->eventQueue_.pop_front();
        return engine->store(std::move(event));
    } catch (...) { return nullptr; }
}

const char* gomo_set_rules(gomo_engine* engine, const char* rules_json) {
    if (!engine) return kInvalidHandleJson;
    try {
        if (!rules_json) {
            return engine->errorResult(ResultCode::InvalidJson, "rules_json must not be null");
        }
        const auto parsed = readRules(rules_json);
        if (!parsed) {
            return engine->errorResult(ResultCode::InvalidJson, parsed.error().message);
        }
        const EngineState st = engine->deadline_.state();
        if (st == EngineState::Busy) {
            return engine->errorResult(ResultCode::Busy, "cannot change rules during a search");
        }
        if (st == EngineState::Closed || st == EngineState::Desynced) {
            return engine->errorResult(ResultCode::NotReady, "engine is not ready");
        }
        if (const auto res = engine->deadline_.setRules(*parsed); !res) {
            return engine->engineErrorResult(res.error());
        }
        return engine->okResult();
    } catch (const std::exception& e) {
        return engine->errorResult(ResultCode::NotReady, e.what());
    } catch (...) { return kInternalErrorJson; }
}

const char* gomo_set_options(gomo_engine* engine, const char* options_json) {
    if (!engine) return kInvalidHandleJson;
    try {
        if (!options_json) {
            return engine->errorResult(ResultCode::InvalidJson, "options_json must not be null");
        }
        const auto parsed = readOptions(options_json);
        if (!parsed) {
            return engine->errorResult(ResultCode::InvalidJson, parsed.error().message);
        }
        const EngineState st = engine->deadline_.state();
        if (st == EngineState::Busy) {
            return engine->errorResult(ResultCode::Busy, "cannot set options during a search");
        }
        if (st == EngineState::Closed || st == EngineState::Desynced) {
            return engine->errorResult(ResultCode::NotReady, "engine is not ready");
        }
        for (const auto& [name, value] : *parsed) {
            if (const auto res = engine->deadline_.setOption(name, value); !res) {
                return engine->engineErrorResult(
                    res.error(), "option '" + name + "': " + engineErrorMessage(res.error()));
            }
        }
        engine->transport_.pump();
        return engine->okResult();
    } catch (const std::exception& e) {
        return engine->errorResult(ResultCode::NotReady, e.what());
    } catch (...) { return kInternalErrorJson; }
}

const char* gomo_start_search(gomo_engine* engine, const char* position_json,
                              const char* limits_json) {
    if (!engine) return kInvalidHandleJson;
    try {
        if (!position_json) {
            return engine->errorResult(ResultCode::InvalidJson, "position_json must not be null");
        }
        if (!limits_json) {
            return engine->errorResult(ResultCode::InvalidJson, "limits_json must not be null");
        }
        const auto pos = readPosition(position_json);
        if (!pos) return engine->errorResult(ResultCode::InvalidJson, pos.error().message);
        const auto lim = readSearchLimits(limits_json);
        if (!lim) return engine->errorResult(ResultCode::InvalidJson, lim.error().message);

        if (!engine->hasEncoder_ && (lim->multiPv != 1 || lim->minSecondMoveDistance != 0)) {
            return engine->engineErrorResult(EngineError::Unsupported);
        }
        engine->search_ = *lim;
        if (const auto started = engine->deadline_.startSearch(*pos, lim->limits, engine->sink_);
            !started) {
            return engine->engineErrorResult(started.error());
        }
        engine->transport_.pump();
        return engine->okResult();
    } catch (const std::exception& e) {
        return engine->errorResult(ResultCode::NotReady, e.what());
    } catch (...) { return kInternalErrorJson; }
}

const char* gomo_feed_line(gomo_engine* engine, const char* line) {
    if (!engine) return kInvalidHandleJson;
    try {
        if (!line) return engine->errorResult(ResultCode::InvalidJson, "line must not be null");
        std::string_view sv{line};
        if (sv.ends_with('\r')) sv.remove_suffix(1);
        if (hasNewline(sv)) {
            return engine->errorResult(ResultCode::InvalidJson, "line must not contain newlines");
        }
        engine->transport_.feed(sv);
        engine->transport_.pump();
        return engine->okResult();
    } catch (const std::exception& e) {
        return engine->errorResult(ResultCode::NotReady, e.what());
    } catch (...) { return kInternalErrorJson; }
}

const char* gomo_feed_closed(gomo_engine* engine) {
    if (!engine) return kInvalidHandleJson;
    try {
        engine->transport_.feedClosed(CloseReason::Eof);
        engine->transport_.pump();
        return engine->okResult();
    } catch (const std::exception& e) {
        return engine->errorResult(ResultCode::NotReady, e.what());
    } catch (...) { return kInternalErrorJson; }
}

const char* gomo_tick(gomo_engine* engine, int64_t now_ms) {
    if (!engine) return kInvalidHandleJson;
    try {
        if (now_ms > engine->lastTickMs_) {
            const std::int64_t delta = now_ms - engine->lastTickMs_;
            engine->lastTickMs_      = now_ms;
            engine->scheduler_.advance(std::chrono::milliseconds{delta});
        }
        engine->transport_.pump();
        return engine->okResult();
    } catch (const std::exception& e) {
        return engine->errorResult(ResultCode::NotReady, e.what());
    } catch (...) { return kInternalErrorJson; }
}

const char* gomo_stop(gomo_engine* engine) {
    if (!engine) return kInvalidHandleJson;
    try {
        const EngineState st = engine->deadline_.state();
        if (st == EngineState::Closed || st == EngineState::Desynced) {
            return engine->errorResult(ResultCode::NotReady, "engine is not ready");
        }
        const StopResult result = engine->deadline_.requestStop();
        engine->transport_.pump();
        return engine->store(makeStopResultJson(result));
    } catch (const std::exception& e) {
        return engine->errorResult(ResultCode::NotReady, e.what());
    } catch (...) { return kInternalErrorJson; }
}

const char* gomo_send_raw(gomo_engine* engine, const char* line) {
    if (!engine) return kInvalidHandleJson;
    try {
        if (!line) return engine->errorResult(ResultCode::InvalidJson, "line must not be null");
        const std::string_view sv{line};
        if (hasNewline(sv)) {
            return engine->errorResult(ResultCode::InvalidJson, "line must not contain newlines");
        }
        const EngineState st = engine->deadline_.state();
        if (st == EngineState::Closed || st == EngineState::Desynced) {
            return engine->errorResult(ResultCode::NotReady, "engine is not ready");
        }
        if (const auto res = engine->deadline_.sendRaw(sv); !res) {
            return engine->engineErrorResult(res.error());
        }
        engine->transport_.pump();
        return engine->okResult();
    } catch (const std::exception& e) {
        return engine->errorResult(ResultCode::NotReady, e.what());
    } catch (...) { return kInternalErrorJson; }
}

const char* gomo_capabilities(gomo_engine* engine) {
    if (!engine) return kInvalidHandleJson;
    try {
        return engine->store(toJson(engine->deadline_.capabilities()));
    } catch (const std::exception& e) {
        return engine->errorResult(ResultCode::NotReady, e.what());
    } catch (...) { return kInternalErrorJson; }
}

const char* gomo_state(gomo_engine* engine) {
    if (!engine) return kInvalidHandleJson;
    try {
        return engine->store(makeStateJson(engine->deadline_.state()));
    } catch (const std::exception& e) {
        return engine->errorResult(ResultCode::NotReady, e.what());
    } catch (...) { return kInternalErrorJson; }
}

const char* gomo_engine_info(gomo_engine* engine) {
    if (!engine) return nullptr;
    try {
        const auto info = engine->deadline_.engineInfo();
        if (!info) return nullptr;
        return engine->store(toJson(*info));
    } catch (...) { return nullptr; }
}

void gomo_free(const char* str) { (void)str; }

}  // extern "C"
