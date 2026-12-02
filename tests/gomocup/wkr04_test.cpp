#include <doctest.h>

#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "gomo/gomocup/gomocup_encode.hpp"
#include "gomo/gomocup/gomocup_engine.hpp"

using namespace gomo;

namespace {

using Lines = std::vector<std::string>;

/// Implements only writeLine, like every transport written before writeLines existed.
class LineOnlyTransport final : public Transport {
  public:
    std::expected<void, TransportError> start(TransportListener&) override { return {}; }
    std::expected<void, TransportError> writeLine(std::string_view line) override {
        if (line == failOn) return std::unexpected(TransportError::IoError);
        written.emplace_back(line);
        return {};
    }
    void close() override {}

    Lines       written;
    std::string failOn;
};

/// Records each call: a writeLine is a unit of one, a writeLines call is one unit.
class UnitTransport final : public Transport {
  public:
    std::expected<void, TransportError> start(TransportListener&) override { return {}; }
    std::expected<void, TransportError> writeLine(std::string_view line) override {
        std::lock_guard lock(m);
        units.push_back({std::string{line}});
        return {};
    }
    std::expected<void, TransportError> writeLines(
        std::span<const std::string_view> lines) override {
        std::lock_guard lock(m);
        units.emplace_back(lines.begin(), lines.end());
        return {};
    }
    void close() override {}

    std::mutex         m;
    std::vector<Lines> units;
};

struct NullSink final : EventSink {
    void onEvent(const SearchEvent&) override {}
};

Position withMoves(std::vector<Coord> moves, int w = 15, int h = 15) {
    auto p = Position::create(w, h);
    REQUIRE(p);
    for (Coord c : moves) REQUIRE(p->play(c));
    return *p;
}

}  // namespace

TEST_CASE("wkr04_default_loop: a writeLine-only transport gets each line in order") {
    LineOnlyTransport      t;
    Transport&             base    = t;
    const std::string_view lines[] = {"BOARD", "7,7,1", "DONE"};
    REQUIRE(base.writeLines(lines));
    CHECK(t.written == Lines{"BOARD", "7,7,1", "DONE"});
}

TEST_CASE("wkr04_default_loop: the default stops at the first refused line and returns its error") {
    LineOnlyTransport t;
    t.failOn                       = "7,7,1";
    const std::string_view lines[] = {"BOARD", "7,7,1", "DONE"};
    auto                   sent    = static_cast<Transport&>(t).writeLines(lines);
    REQUIRE_FALSE(sent);
    CHECK(sent.error() == TransportError::IoError);
    CHECK(t.written == Lines{"BOARD"});
}

TEST_CASE("wkr04_group: heads run to the terminator, other lines stand alone") {
    const Lines lines{"START 15", "INFO rule 0", "BOARD", "7,7,1", "DONE", "YXSTOP"};
    const auto  units = encode::groupUnits(lines, encode::gomocupBlocks());
    REQUIRE(units.size() == 4);
    CHECK(units[2].begin == 2);
    CHECK(units[2].end == 5);
    CHECK(units[3].begin == 5);
    CHECK(units[3].end == 6);
}

TEST_CASE("wkr04_group: every Gomocup head, an empty block, and a block without its terminator") {
    for (const char* head : {"BOARD", "YXBOARD", "SWAP2BOARD", "YXBLOCK"}) {
        const Lines lines{head, "DONE", "BEGIN"};
        const auto  units = encode::groupUnits(lines, encode::gomocupBlocks());
        REQUIRE(units.size() == 2);
        CHECK(units[0].end == 2);
    }
    const Lines open{"BOARD", "7,7,1"};
    const auto  units = encode::groupUnits(open, encode::gomocupBlocks());
    REQUIRE(units.size() == 1);
    CHECK(units[0].end == 2);
    CHECK(encode::groupUnits(Lines{}, encode::gomocupBlocks()).empty());
    // No terminator in the rule: nothing is a block.
    CHECK(encode::groupUnits(open, encode::BlockRule{{"BOARD"}, ""}).size() == 2);
}

TEST_CASE("wkr04_block_one_write: a BOARD block reaches the transport in one writeLines call") {
    UnitTransport t;
    GomocupEngine e{t};
    REQUIRE(e.open());
    NullSink sink;
    REQUIRE(e.startSearch(withMoves({{7, 7}, {8, 7}}), Limits{}, sink));
    REQUIRE(t.units.size() == 3);
    CHECK(t.units[0] == Lines{"START 15"});
    CHECK(t.units[1] == Lines{"INFO rule 0"});
    CHECK(t.units[2] == Lines{"BOARD", "7,7,1", "8,7,2", "DONE"});
}

TEST_CASE("wkr04_block_one_write: a script with no block uses writeLine only") {
    UnitTransport t;
    GomocupEngine e{t};
    REQUIRE(e.open());
    NullSink sink;
    REQUIRE(e.startSearch(withMoves({}), Limits{}, sink));
    for (const Lines& unit : t.units) CHECK(unit.size() == 1);
    CHECK(t.units.back() == Lines{"BEGIN"});
}

TEST_CASE("wkr04_block_one_write: a custom encoder's YXBOARD block with walls is one unit") {
    UnitTransport  t;
    RequestEncoder encoder = [](const SearchRequest&) -> std::expected<Lines, EngineError> {
        return Lines{"INFO rule 0", "YXBOARD", "7,7,1", "3,3,3", "DONE"};
    };
    GomocupEngine e{t, {}, encoder};
    REQUIRE(e.open());
    NullSink sink;
    REQUIRE(e.startSearch(withMoves({{7, 7}}), Limits{}, sink));
    REQUIRE(t.units.size() == 2);
    CHECK(t.units[1] == Lines{"YXBOARD", "7,7,1", "3,3,3", "DONE"});
}

TEST_CASE("wkr04_block_one_write: an old fake still receives every line, in order") {
    LineOnlyTransport t;
    GomocupEngine     e{t};
    REQUIRE(e.open());
    NullSink sink;
    REQUIRE(e.startSearch(withMoves({{7, 7}, {8, 7}}), Limits{}, sink));
    CHECK(t.written == Lines{"START 15", "INFO rule 0", "BOARD", "7,7,1", "8,7,2", "DONE"});
}

TEST_CASE("wkr04_block_one_write: a refused block fails the search as a refused line does") {
    LineOnlyTransport t;
    t.failOn = "7,7,1";
    GomocupEngine e{t};
    REQUIRE(e.open());
    NullSink sink;
    auto     started = e.startSearch(withMoves({{7, 7}, {8, 7}}), Limits{}, sink);
    REQUIRE_FALSE(started);
    CHECK(started.error() == EngineError::TransportFailed);
}
