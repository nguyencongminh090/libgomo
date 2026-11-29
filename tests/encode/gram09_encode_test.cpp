// GRAM-09: setter shape, format(Value) on lex formatters, and byte-identical encoders.
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <doctest.h>

#include "gomo/core/command_port.hpp"
#include "gomo/core/token.hpp"
#include "gomo/gomocup/gomocup_encode.hpp"
#include "gomo/gtp/gtp_encode.hpp"
#include "gomo/katagomo/katagomo_encode.hpp"
#include "legacy_encoders.hpp"

using namespace gomo;
using namespace std::chrono_literals;

namespace {

constexpr auto       kMaxInt = std::numeric_limits<std::int64_t>::max();
constexpr std::array kBoardRules{BoardRule::Freestyle, BoardRule::Standard, BoardRule::Renju};
constexpr std::array<std::optional<std::chrono::milliseconds>, 7> kTurnTimes{
    std::nullopt, 0ms, 1ms, 999ms, 1000ms, 1001ms, 123456ms};

SearchRequest makeRequest(int width, int height, BoardLayout layout = {}) {
    auto position = Position::create(width, height, std::move(layout));
    REQUIRE(position.has_value());
    return SearchRequest{.position = std::move(*position)};
}

}  // namespace

TEST_CASE("gram09_setter: a setter command formats as INFO key value") {
    CHECK(formatSetter({.key = "caro", .value = std::int64_t{8}}) == "INFO caro 8");

    const auto command = setterCommand({.key = "timeout_turn", .value = std::int64_t{1000}});
    CHECK(commandLines(command) == std::vector<std::string>{"INFO timeout_turn 1000"});
    CHECK(std::holds_alternative<Command::None>(command.completion));

    CHECK(
        formatSetter({.verb = "kata-set-param", .key = "maxVisits", .value = std::int64_t{100}}) ==
        "kata-set-param maxVisits 100");
    CHECK(formatSetter({.key = "WALL", .value = Coord{3, 4}}) == "INFO WALL 3,4");
    CHECK(formatSetter({.key = "TORUS", .value = true}) == "INFO TORUS 1");
    CHECK(formatSetter({.key = "x", .value = 0.5}) == "INFO x 0.5");
    CHECK(formatSetter({.key = "s", .value = std::string{"abc"}}) == "INFO s abc");
    CHECK(formatSetter({.key = "s", .value = std::string{}}) == "INFO s ");
}

TEST_CASE("gram09_setter: a setter command is accepted by the default canExecute") {
    struct TestPort : CommandPort {
        std::expected<void, EngineError> execute(const Command&, EventSink&,
                                                 CommandOptions) override {
            return {};
        }
    };

    const TestPort port;
    CHECK(port.canExecute(setterCommand({.key = "caro", .value = std::int64_t{8}})));
}

TEST_CASE("gram09_value: format(Value) prints what it printed before") {
    const Value corpus[] = {false,
                            true,
                            std::int64_t{0},
                            std::int64_t{-7},
                            std::numeric_limits<std::int64_t>::min(),
                            kMaxInt,
                            0.0,
                            -0.0,
                            0.5,
                            1.0,
                            1.0 / 3,
                            1e21,
                            1e-7,
                            123456.789,
                            -2.5,
                            std::string{},
                            std::string{"a b"},
                            Coord{0, 0},
                            Coord{1023, 5},
                            Move{{7, 7}, Side::Black},
                            Move{{7, 7}, Side::White},
                            std::vector<Coord>{},
                            std::vector<Coord>{{0, 0}, {14, 14}},
                            std::vector<Move>{{{7, 7}, Side::Black}, {{8, 7}, Side::White}}};

    for (const Value& value : corpus) {
        CHECK(gomo::format(value) == gomo::legacy::format(value));
        if (const auto* integer = std::get_if<std::int64_t>(&value)) {
            CHECK(gomo::format(value) == lex::formatInt(*integer));
        } else if (const auto* number = std::get_if<double>(&value)) {
            CHECK(gomo::format(value) == lex::formatDouble(*number));
        } else if (const auto* coord = std::get_if<Coord>(&value)) {
            CHECK(gomo::format(value) == lex::formatCoord(*coord));
        }
    }

    CHECK(gomo::format(Value{true}) == "1");
    CHECK(gomo::format(Value{std::int64_t{-7}}) == "-7");
    CHECK(gomo::format(Value{0.5}) == "0.5");
    CHECK(gomo::format(Value{1.0}) == "1");
    CHECK(gomo::format(Value{1e21}) == "1e+21");
    CHECK(gomo::format(Value{-0.0}) == "-0");
    CHECK(gomo::format(Value{Coord{3, 4}}) == "3,4");
    CHECK(gomo::format(Value{Move{{7, 7}, Side::White}}) == "7,7,2");
    CHECK(gomo::format(Value{std::vector<Coord>{{0, 0}, {14, 14}}}) == "0,0 14,14");
    CHECK(gomo::format(Value{std::vector<Coord>{}}) == "");
    CHECK(gomo::format(Value{std::string{"a b"}}) == "a b");
}

TEST_CASE("gram09_gomocup: the default Gomocup script is byte-identical") {
    constexpr std::array sizes{Coord{15, 15}, Coord{20, 20}, Coord{1, 1}, Coord{15, 20},
                               Coord{1024, 3}};
    constexpr std::array openings{OpeningRule::FreeOpen, OpeningRule::Swap1, OpeningRule::Swap2};
    constexpr std::array<std::optional<std::int64_t>, 3> nodeCounts{std::nullopt, 0, kMaxInt};
    constexpr Limits                                     fullLimits{
                                            .turnTime = 1000ms, .matchTime = 180000ms, .maxDepth = 12, .maxNodes = kMaxInt};

    const auto check = [](const SearchRequest& request, std::string_view description) {
        CHECK_MESSAGE(encode::defaultGomocupRequest(request) ==
                          legacy::defaultGomocupRequest(request),
                      description, ", ", request.position.width(), "x", request.position.height(),
                      ", board rule ", static_cast<int>(request.rules.board), ", opening ",
                      static_cast<int>(request.rules.opening), ", ",
                      request.position.moves().size(), " moves");
    };

    for (const bool withLimits : {false, true}) {
        CAPTURE(withLimits);
        const auto maxMoves = withLimits ? std::optional{225} : std::nullopt;
        const auto limits   = withLimits ? fullLimits : Limits{};
        for (const Coord size : sizes) {
            auto request   = makeRequest(size.x, size.y);
            request.limits = limits;
            for (const auto opening : openings) {
                for (const auto board : kBoardRules) {
                    request.rules = {.board = board, .opening = opening, .maxMoves = maxMoves};
                    check(request, "board and rules matrix");
                }
            }

            request.rules = {.maxMoves = maxMoves};
            REQUIRE(request.position.play({size.x - 1, size.y - 1}).has_value());
            check(request, "one move");
            if (size.x > 1) {
                REQUIRE(request.position.play({0, 0}).has_value());
                REQUIRE(request.position.play({1, 0}).has_value());
                check(request, "three moves");
            }
        }

        auto request           = makeRequest(15, 15);
        request.rules.maxMoves = maxMoves;
        request.limits         = limits;
        for (const auto turnTime : kTurnTimes) {
            request.limits.turnTime = turnTime;
            CAPTURE(turnTime.value_or(-1ms).count());
            for (const auto maxNodes : nodeCounts) {
                request.limits.maxNodes = maxNodes;
                CAPTURE(maxNodes.value_or(-1));
                check(request, "turn time and node limit matrix");
            }
        }
    }

    auto extended = makeRequest(15, 15);
    extended.rules.extensions.emplace("caro", std::int64_t{8});
    check(extended, "rule extension");
    check(makeRequest(15, 15, {.blocked = {{3, 3}}}), "blocked layout");
}

TEST_CASE("gram09_board: boardBlock lines are byte-identical") {
    const std::array                 moves{Move{{0, 0}, Side::Black}, Move{{1, 1}, Side::White},
                           Move{{10, 2}, Side::Black}, Move{{3, 11}, Side::White},
                           Move{{12, 14}, Side::Black}};
    const std::array<std::string, 1> wall{"3,3,3"};
    const std::array<std::span<const std::string>, 2> extras{std::span<const std::string>{}, wall};

    for (const std::string_view command : {"BOARD", "YXBOARD", ""}) {
        for (const std::size_t count : {0U, 1U, 2U, 5U}) {
            const auto played = std::span{moves}.first(count);
            for (const auto extra : extras) {
                CHECK(encode::boardBlock(command, played, extra) ==
                      legacy::boardBlock(command, played, extra));
            }
        }
    }
}

TEST_CASE("gram09_gtp: the default GTP commands are byte-identical") {
    using Milliseconds = std::chrono::milliseconds;
    constexpr std::array sizes{Coord{15, 15}, Coord{19, 19}, Coord{15, 20}, Coord{26, 26},
                               Coord{626, 15}};
    constexpr std::array<std::optional<Milliseconds>, 6> analyzeIntervals{
        std::nullopt, 0ms, 9ms, 10ms, 15ms, 1000ms};
    constexpr std::array<std::optional<std::int64_t>, 3> nodeCounts{std::nullopt, 1, kMaxInt};

    const auto check = [](const SearchRequest& request, std::optional<Milliseconds> interval) {
        CHECK(encode::defaultGtpRequest(request, interval) ==
              legacy::defaultGtpRequest(request, interval));
    };

    for (const Coord size : sizes) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        auto request = makeRequest(size.x, size.y);
        for (const auto board : kBoardRules) {
            request.rules.board = board;
            check(request, std::nullopt);
        }
        REQUIRE(request.position.play({size.x - 1, 0}).has_value());
        REQUIRE(request.position.play({0, 1}).has_value());
        REQUIRE(request.position.play({1, 2}).has_value());
        for (const auto interval : analyzeIntervals) check(request, interval);
    }

    auto request           = makeRequest(15, 15);
    request.rules.maxMoves = 225;
    for (const auto turnTime : kTurnTimes) {
        request.limits.turnTime = turnTime;
        for (const auto maxNodes : nodeCounts) {
            request.limits.maxNodes = maxNodes;
            for (const auto interval : analyzeIntervals) check(request, interval);
        }
    }

    request.limits = {.matchTime = 180000ms};
    check(request, std::nullopt);
    request.limits = {.maxDepth = 12};
    check(request, std::nullopt);
    request.limits        = {};
    request.rules.opening = OpeningRule::Swap1;
    check(request, std::nullopt);
}

TEST_CASE("gram09_katagomo: the default KataGomo script is byte-identical") {
    constexpr std::array sizes{Coord{15, 15}, Coord{20, 20}, Coord{15, 20}};
    constexpr std::array<std::optional<std::chrono::milliseconds>, 3> turnTimes{std::nullopt, 0ms,
                                                                                1001ms};
    constexpr std::array<std::optional<std::int64_t>, 2> nodeCounts{std::nullopt, kMaxInt};

    const auto check = [](const SearchRequest& request) {
        CHECK(encode::defaultKataGomoRequest(request) == legacy::defaultKataGomoRequest(request));
    };

    for (const Coord size : sizes) {
        auto request = makeRequest(size.x, size.y);
        for (const auto board : kBoardRules) {
            request.rules.board = board;
            check(request);
        }
    }

    auto request = makeRequest(15, 15);
    REQUIRE(request.position.play({7, 7}).has_value());
    REQUIRE(request.position.play({8, 7}).has_value());
    REQUIRE(request.position.play({10, 12}).has_value());
    check(request);
    request.rules.maxMoves = 225;
    for (const auto turnTime : turnTimes) {
        request.limits.turnTime = turnTime;
        for (const auto maxNodes : nodeCounts) {
            request.limits.maxNodes = maxNodes;
            check(request);
        }
    }

    request.limits = {.matchTime = 180000ms};
    check(request);
    request.limits = {.maxDepth = 12};
    check(request);
    request.limits        = {};
    request.rules.opening = OpeningRule::Swap2;
    check(request);
    request.rules = {};
    request.rules.extensions.emplace("caro", std::int64_t{8});
    check(request);
    check(makeRequest(15, 15, {.blocked = {{3, 3}}}));
}
