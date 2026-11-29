// CLI-09: extension commands, parse rules and rule/layout keys end to end through the real stack
// (fake engine -> RawLogTransport -> GomocupEngine -> DeadlineEngine -> Session). The test
// thread plays the UI thread, as in session_test.cpp.
#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/command_parser.hpp"
#include "core/event_queue.hpp"
#include "core/game.hpp"
#include "core/session.hpp"
#include "legacy/extension_file.hpp"
#include "legacy/gomocup_protocol.hpp"
#include "legacy/to_profile.hpp"
#include "wiring/engine_stack.hpp"
#include "wiring/gomocup_protocol.hpp"

using namespace std::chrono_literals;
using gomo::CustomEvent;
using gomo::Limits;
using gomo::MessageEvent;
using gomo::Value;
using namespace gomo::cli;
using namespace gomo::cli::legacy_ext;

namespace {

using Lines = std::vector<std::string>;

constexpr std::string_view kExt = R"(# test definitions
command echo name=ECHO args=string until=custom:hello|error
command mark name="ECHO MESSAGE MARK" args=coords until=token:MARK
command fire name="INFO fire" args=int
command pos name=ECHO setup=position block=position terminator=DONE
parse hello regex="^MESSAGE HELLO (\d+),(\d+)$" fields=x:int,y:int
)";

struct Rig {
    std::mutex               mutex;
    std::condition_variable  cv;
    std::uint64_t            wakes{0};
    EventQueue               queue{[this] {
        {
            std::scoped_lock lock(mutex);
            ++wakes;
        }
        cv.notify_all();
    }};
    std::vector<QueueItem>   log;
    std::unique_ptr<Session> session;

    Rig() {
        Extensions ext;
        REQUIRE(parseExtensionFile("t.ext", kExt, ext).empty());
        REQUIRE(checkGomocupParseRules(ext.parseRules).empty());
        EngineStackOptions options;
        options.process.program = GOMO_FAKE_GOMOCUP;
        options.deadline.grace  = 300ms;
        options.extraParser     = extensionLineParser(ext.parseRules);
        auto game               = Game::create();
        REQUIRE(game);
        game->setLimits(Limits{.turnTime = 5000ms});
        session =
            std::make_unique<Session>(std::move(*game), queue, gomocupFactory(std::move(options)));
        session->setExtensions(toProfile(ext).commands);
        REQUIRE(session->start());
    }
    ~Rig() { session.reset(); }
    Rig(const Rig&)            = delete;
    Rig& operator=(const Rig&) = delete;

    template <class Pred> bool waitFor(Pred done, std::chrono::milliseconds limit = 10s) {
        const auto deadline = std::chrono::steady_clock::now() + limit;
        for (;;) {
            std::uint64_t seen = 0;
            {
                std::scoped_lock lock(mutex);
                seen = wakes;
            }
            auto items = session->processEvents();
            log.insert(log.end(), items.begin(), items.end());
            if (done()) return true;
            std::unique_lock lock(mutex);
            if (!cv.wait_until(lock, deadline, [&] { return wakes != seen; })) return done();
        }
    }

    template <class S> bool waitState() {
        return waitFor([this] { return std::holds_alternative<S>(session->state()); });
    }

    std::expected<Handled, SessionError> act(std::string_view line) {
        auto action = parseCommand(line, session->extensionNames());
        REQUIRE(action);
        return session->handle(*action);
    }

    [[nodiscard]] Lines lines(LineDirection direction) const {
        Lines out;
        for (const auto& item : log) {
            if (const auto* raw = std::get_if<RawLine>(&item); raw && raw->direction == direction) {
                out.push_back(raw->text);
            }
        }
        return out;
    }

    [[nodiscard]] bool sent(std::string_view text) const {
        return std::ranges::contains(lines(LineDirection::Sent), text);
    }
};

}  // namespace

TEST_CASE("cli09_session: a command runs until its parse rule's CustomEvent") {
    Rig r;
    CHECK(r.session->extensionNames() == Lines{"echo", "mark", "fire", "pos"});
    REQUIRE(r.act(R"(echo "MESSAGE HELLO 3,4")"));
    CHECK(std::holds_alternative<SessionState::Busy>(r.session->state()));
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.sent("ECHO MESSAGE HELLO 3,4"));

    const CustomEvent hello{"hello", {{"x", std::int64_t{3}}, {"y", std::int64_t{4}}}};
    const auto        ended = std::ranges::find_if(r.log, [&](const QueueItem& item) {
        const auto* event = std::get_if<EngineEvent>(&item);
        return event && event->last && event->event == gomo::SearchEvent{hello};
    });
    CHECK(ended != r.log.end());
    // The console sees the same line as a custom one (colour `custom`).
    const auto raw = std::ranges::find_if(r.log, [](const QueueItem& item) {
        const auto* line = std::get_if<RawLine>(&item);
        return line && line->text == "MESSAGE HELLO 3,4";
    });
    REQUIRE(raw != r.log.end());
    CHECK(std::get<RawLine>(*raw).kind == LineKind::Custom);
}

TEST_CASE("cli09_session: an error reply ends a command whose until names error") {
    Rig r;
    REQUIRE(r.act("echo \"ERROR nope\""));
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.session->lastError() == "ERROR nope");
}

TEST_CASE("cli09_session: coordinate args, token until and a None command") {
    Rig r;
    REQUIRE(r.act("mark h8 0,0"));
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.sent("ECHO MESSAGE MARK 7,7 0,0"));

    REQUIRE(r.act("fire 2"));
    CHECK(std::holds_alternative<SessionState::Idle>(r.session->state()));
    REQUIRE(r.waitFor([&] { return r.sent("INFO fire 2"); }));
}

TEST_CASE("cli09_session: bad arguments and unknown names send nothing") {
    Rig        r;
    const auto refused = r.act("fire x");
    REQUIRE_FALSE(refused);
    CHECK(refused.error().text == "fire: argument 1 must be int, got 'x'");
    const auto off = r.act("mark z99");
    REQUIRE_FALSE(off);
    CHECK(r.session->handle(ExtCall{"nothing", {}, false}).error().text ==
          "unknown extension command 'nothing'");
    REQUIRE(r.act("fire 1"));
    REQUIRE(r.waitFor([&] { return r.sent("INFO fire 1"); }));
    const Lines sent = r.lines(LineDirection::Sent);
    CHECK(std::ranges::none_of(sent, [](const std::string& l) { return l.starts_with("ECHO"); }));
    CHECK_FALSE(r.sent("INFO fire x"));
}

TEST_CASE("cli09_session: setup and block send the position around the command") {
    Rig r;
    REQUIRE(r.act("play h8"));
    REQUIRE(r.act("pos"));
    REQUIRE(r.waitFor([&] { return r.sent("ECHO"); }));
    const Lines sent  = r.lines(LineDirection::Sent);
    const auto  start = std::ranges::find(sent, "START 15");
    REQUIRE(start != sent.end());
    const Lines tail(start, sent.end());
    CHECK(tail == Lines{"START 15", "INFO rule 0", "INFO timeout_turn 5000", "YXBOARD", "7,7,2",
                        "DONE", "ECHO", "7,7,2", "DONE"});
}

TEST_CASE("cli09_entries: ext rule, layout and clear reach the engine as INFO lines") {
    Rig r;
    REQUIRE(r.act("ext rule caro 8"));
    REQUIRE(r.act("ext layout cross_portal 1"));
    REQUIRE(r.act("go time=100"));
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.sent("INFO caro 8"));
    CHECK(r.sent("INFO cross_portal 1"));

    REQUIRE(r.act("ext clear"));
    r.log.clear();
    REQUIRE(r.act("go time=100"));
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.sent("START 15"));
    CHECK_FALSE(r.sent("INFO caro 8"));
    CHECK_FALSE(r.sent("INFO cross_portal 1"));
}

TEST_CASE("cli09_entries: file entries apply to the game like ext commands") {
    Extensions ext;
    REQUIRE(
        parseExtensionFile("t.ext", "rule caro=8\nlayout cross_portal=1 size=2\n", ext).empty());
    auto game = Game::create();
    REQUIRE(game);
    for (const ExtEntry& entry : ext.entries) {
        REQUIRE(game->apply(ExtSet{entry.target, entry.key, entry.value}));
    }
    CHECK(game->rules().extensions.at("caro") == Value{std::int64_t{8}});
    CHECK(game->layout().extensions.at("cross_portal") == Value{std::int64_t{1}});
    CHECK(game->layout().extensions.at("size") == Value{std::int64_t{2}});
}
