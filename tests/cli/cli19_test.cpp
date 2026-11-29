// CLI-19: multi-protocol CLI flag parsing (--protocol gomocup|gtp|katagomo), protocol adapters,
// and fake-transport Session integration tests for GTP and KataGomo.
#include <doctest.h>

#include <atomic>
#include <chrono>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "core/cli_args.hpp"
#include "core/command_parser.hpp"
#include "core/event_queue.hpp"
#include "core/game.hpp"
#include "core/session.hpp"
#include "gomo/transport/transport.hpp"
#include "wiring/engine_stack.hpp"
#include "wiring/gtp_protocol.hpp"
#include "wiring/katagomo_protocol.hpp"

using namespace std::chrono_literals;
using gomo::BoardRule;
using gomo::CloseReason;
using gomo::Coord;
using gomo::OpeningRule;
using gomo::Rules;
using gomo::Transport;
using gomo::TransportError;
using gomo::TransportListener;
using gomo::cli::EngineLink;
using gomo::cli::EngineStackOptions;
using gomo::cli::EventQueue;
using gomo::cli::Game;
using gomo::cli::Generation;
using gomo::cli::GtpProtocol;
using gomo::cli::KataGomoProtocol;
using gomo::cli::Protocol;
using gomo::cli::Session;
using gomo::cli::SessionState;

namespace {

// Minimal scripted Transport for GTP / KataGomo session tests. Replies are pushed on a dedicated
// helper thread after a matching trigger line is written, matching ProcessTransport's threading.
class ScriptedTransport final : public Transport {
  public:
    using Responder = std::function<std::vector<std::string>(std::string_view line)>;

    explicit ScriptedTransport(Responder responder) : responder_(std::move(responder)) {}

    ~ScriptedTransport() override { close(); }

    [[nodiscard]] std::expected<void, TransportError> start(TransportListener& listener) override {
        std::lock_guard lock(mutex_);
        listener_ = &listener;
        return {};
    }

    [[nodiscard]] std::expected<void, TransportError> writeLine(std::string_view line) override {
        std::vector<std::string> replies;
        {
            std::lock_guard lock(mutex_);
            if (closed_) return std::unexpected(TransportError::Closed);
            written_.emplace_back(line);
            if (responder_) replies = responder_(line);
        }
        if (!replies.empty()) {
            std::lock_guard lock(replyMutex_);
            pending_.insert(pending_.end(), replies.begin(), replies.end());
            if (!worker_.joinable()) {
                worker_ = std::thread([this] { deliverLoop(); });
            }
        }
        return {};
    }

    void close() override {
        TransportListener* listener = nullptr;
        {
            std::lock_guard lock(mutex_);
            if (closed_) return;
            closed_  = true;
            listener = listener_;
        }
        if (worker_.joinable()) worker_.join();
        if (listener) listener->onClosed(CloseReason::Requested);
    }

  private:
    void deliverLoop() {
        for (;;) {
            std::string next;
            {
                std::lock_guard lock(replyMutex_);
                if (pending_.empty()) {
                    std::lock_guard mlock(mutex_);
                    if (closed_) return;
                    std::this_thread::sleep_for(1ms);
                    continue;
                }
                next = std::move(pending_.front());
                pending_.erase(pending_.begin());
            }
            TransportListener* listener = nullptr;
            {
                std::lock_guard lock(mutex_);
                if (closed_) return;
                listener = listener_;
            }
            if (listener) listener->onLine(next);
        }
    }

    Responder                responder_;
    std::mutex               mutex_;
    TransportListener*       listener_{nullptr};
    bool                     closed_{false};
    std::vector<std::string> written_;
    std::mutex               replyMutex_;
    std::vector<std::string> pending_;
    std::thread              worker_;
};

Game makeGame() {
    auto created = Game::create();
    REQUIRE(created);
    return std::move(*created);
}

bool waitIdle(Session& session) {
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (std::chrono::steady_clock::now() < deadline) {
        (void)session.processEvents();
        if (std::holds_alternative<SessionState::Idle>(session.state())) return true;
        std::this_thread::sleep_for(5ms);
    }
    return false;
}

}  // namespace

TEST_CASE("cli19_args: --protocol parses gomocup, gtp, and katagomo and rejects invalid values") {
    const std::vector<std::string_view> defArgs = {"--engine", "e"};
    auto                                defCfg  = gomo::cli::parseArgs(defArgs);
    REQUIRE(defCfg);
    CHECK(defCfg->protocol == Protocol::Gomocup);

    const std::vector<std::string_view> gtpArgs = {"--engine", "e", "--protocol", "gtp"};
    auto                                gtpCfg  = gomo::cli::parseArgs(gtpArgs);
    REQUIRE(gtpCfg);
    CHECK(gtpCfg->protocol == Protocol::Gtp);

    const std::vector<std::string_view> kataArgs = {"--engine", "e", "--protocol=katagomo"};
    auto                                kataCfg  = gomo::cli::parseArgs(kataArgs);
    REQUIRE(kataCfg);
    CHECK(kataCfg->protocol == Protocol::KataGomo);

    const std::vector<std::string_view> badArgs = {"--engine", "e", "--protocol", "uci"};
    CHECK_FALSE(gomo::cli::parseArgs(badArgs).has_value());

    const std::vector<std::string_view> dupArgs = {"--engine", "e",          "--protocol",
                                                   "gtp",      "--protocol", "gomocup"};
    CHECK_FALSE(gomo::cli::parseArgs(dupArgs).has_value());
}

TEST_CASE("cli19_protocols: GtpProtocol and KataGomoProtocol capabilities match library adapters") {
    GtpProtocol      gtp;
    KataGomoProtocol kata;
    const Rules      freeRules{.board = BoardRule::Renju, .opening = OpeningRule::FreeOpen};
    const Rules      swapRules{.board = BoardRule::Freestyle, .opening = OpeningRule::Swap2};
    CHECK(gtp.supports(freeRules));
    CHECK_FALSE(gtp.supports(swapRules));
    CHECK(kata.supports(freeRules));
    CHECK_FALSE(kata.supports(swapRules));

    const gomo::SearchRequest req{.rules = freeRules, .position = makeGame().position()};
    const Coord               cell{7, 7};
    CHECK_FALSE(gtp.analyze(req, std::span<const Coord>(&cell, 1)).has_value());
    CHECK_FALSE(kata.analyze(req, std::span<const Coord>(&cell, 1)).has_value());
    CHECK(std::holds_alternative<gomo::Command::None>(gtp.about().completion));
    CHECK(std::holds_alternative<gomo::Command::None>(kata.about().completion));
}

TEST_CASE("cli19_gtp: fake-transport GTP session searches and returns BestMove") {
    EventQueue queue;
    auto       factory = [](EventQueue& q,
                      Generation  gen) -> std::expected<std::unique_ptr<EngineLink>, std::string> {
        auto transport = std::make_unique<ScriptedTransport>([](std::string_view line) {
            // GTP commands carry a numeric prefix id, e.g. `1 boardsize 15`, `4 genmove b`.
            const auto       sp  = line.find(' ');
            std::string_view id  = sp == std::string_view::npos ? "" : line.substr(0, sp);
            std::string_view cmd = sp == std::string_view::npos ? line : line.substr(sp + 1);
            if (cmd.starts_with("genmove ")) {
                return std::vector<std::string>{"=" + std::string(id) + " H8", ""};
            }
            return std::vector<std::string>{"=" + std::string(id), ""};
        });
        EngineStackOptions opts;
        opts.protocol        = Protocol::Gtp;
        opts.process.program = "fake-gtp";
        return gomo::cli::openEngineLink(std::move(transport), q, gen, std::move(opts));
    };

    Session session(makeGame(), queue, factory);
    REQUIRE(session.start());
    // identify() returns Unsupported for GTP (Command::None), leaving the session Idle.
    CHECK_FALSE(session.identify().has_value());
    CHECK(std::holds_alternative<SessionState::Idle>(session.state()));

    // Unsupported swap rules are refused inline.
    auto badRule = gomo::cli::parseCommand("rule freestyle opening swap1");
    REQUIRE(badRule);
    CHECK_FALSE(session.handle(*badRule).has_value());

    // Search returns H8 -> (7, 7) on 15x15 (GTP skips I, so H is column 7, row 8 is y=7).
    auto go = gomo::cli::parseCommand("go");
    REQUIRE(go);
    REQUIRE(session.handle(*go));
    REQUIRE(waitIdle(session));
    REQUIRE(session.bestMove().has_value());
    CHECK(*session.bestMove() == Coord{7, 7});

    // analyze is unsupported on GTP.
    auto analyze = gomo::cli::parseCommand("analyze h8");
    REQUIRE(analyze);
    CHECK_FALSE(session.handle(*analyze).has_value());
}

TEST_CASE("cli19_katagomo: fake-transport KataGomo session searches and returns BestMove") {
    EventQueue queue;
    auto       factory = [](EventQueue& q,
                      Generation  gen) -> std::expected<std::unique_ptr<EngineLink>, std::string> {
        auto transport = std::make_unique<ScriptedTransport>([](std::string_view line) {
            if (line == "DONE") return std::vector<std::string>{"7,7"};
            return std::vector<std::string>{};
        });
        EngineStackOptions opts;
        opts.protocol        = Protocol::KataGomo;
        opts.process.program = "fake-katagomo";
        return gomo::cli::openEngineLink(std::move(transport), q, gen, std::move(opts));
    };

    Session session(makeGame(), queue, factory);
    REQUIRE(session.start());
    CHECK_FALSE(session.identify().has_value());

    auto badRule = gomo::cli::parseCommand("rule freestyle opening swap2");
    REQUIRE(badRule);
    CHECK_FALSE(session.handle(*badRule).has_value());

    auto go = gomo::cli::parseCommand("go");
    REQUIRE(go);
    REQUIRE(session.handle(*go));
    REQUIRE(waitIdle(session));
    REQUIRE(session.bestMove().has_value());
    CHECK(*session.bestMove() == Coord{7, 7});
}
