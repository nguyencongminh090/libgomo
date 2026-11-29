#include <doctest.h>

#include <expected>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gomo/core/line_shape.hpp"
#include "gomo/parse/frame.hpp"
#include "gomo/parse/gtp_parser.hpp"

using namespace gomo;
using grammar::HeadKind;
using grammar::LineShape;
using grammar::ShapeBuilder;
using lex::TokenKind;
using parse::codeLine;
using parse::Frame;
using parse::FrameKind;
using parse::FrameLine;
using parse::Framer;
using parse::FrameRole;
using parse::FrameStep;
using parse::GtpReply;
using parse::LineTest;

namespace {

const SearchEvent kNoEvent{UnparsedEvent{}};

// shapeLine that must succeed.
FrameLine fromShape(LineShape shape) {
    std::expected<FrameLine, std::string> made = parse::shapeLine(std::move(shape));
    REQUIRE(made.has_value());
    return std::move(*made);
}

LineShape pvOpenShape() {
    return ShapeBuilder{"pv-open"}
        .prefix("INFO PV ")
        .slot("index", TokenKind::Natural)
        .emit(kNoEvent);
}
LineShape pvInfoShape() {
    return ShapeBuilder{"pv-info"}.keyword("INFO").slot("rest", TokenKind::Text).emit(kNoEvent);
}
LineShape pvDoneShape() { return ShapeBuilder{"pv-done"}.prefix("INFO PV DONE").emit(kNoEvent); }
LineShape moveShape() { return ShapeBuilder{"move"}.slot("at", TokenKind::Coord).emit(kNoEvent); }

FrameKind pvKind() {
    return FrameKind{
        "pv", fromShape(pvOpenShape()), {fromShape(pvInfoShape())}, fromShape(pvDoneShape())};
}

// A test fixture shaped after the Rapfi/Yixin `INFO PV i` ... `INFO PV DONE` block, with the
// move, SWAP and ERROR lines as terminals. Not a verified engine format.
Framer pvFramer() {
    Framer framer;
    REQUIRE(framer.add(pvKind()).has_value());
    REQUIRE(framer.addTerminal(fromShape(moveShape())).has_value());
    REQUIRE(framer.addTerminal(fromShape(ShapeBuilder{"swap"}.keyword("SWAP").emit(kNoEvent)))
                .has_value());
    REQUIRE(framer
                .addTerminal(fromShape(ShapeBuilder{"error"}
                                           .keyword("ERROR")
                                           .slot("text", TokenKind::Text)
                                           .emit(kNoEvent)))
                .has_value());
    return framer;
}

Framer gtpFramer() {
    Framer framer;
    REQUIRE(framer.add(parse::gtpReplyFrame()).has_value());
    return framer;
}

std::vector<FrameRole> feedAll(Framer& framer, std::initializer_list<std::string_view> lines) {
    std::vector<FrameRole> roles;
    for (std::string_view text : lines) roles.push_back(framer.feed(text).role);
    return roles;
}

FrameStep step(FrameRole role) { return FrameStep{role, std::nullopt}; }

FrameStep ended(FrameRole role, Frame frame) { return FrameStep{role, std::move(frame)}; }

LineTest equalsTo(std::string text) {
    return [text = std::move(text)](std::string_view l) { return l == text; };
}

}  // namespace

TEST_CASE("gram05_check: shapeLine accepts pattern shapes and rejects custom ones") {
    const LineShape custom = grammar::customShape(
        "c", [](std::string_view) -> std::optional<SearchEvent> { return std::nullopt; });
    CHECK_FALSE(parse::shapeLine(custom).has_value());
    CHECK_FALSE(parse::shapeLine(ShapeBuilder{""}.keyword("INFO").emit(kNoEvent)).has_value());
    CHECK_FALSE(parse::shapeLine(LineShape{"no-head-no-slots"}).has_value());

    // No mapper: the placeholder lets the shape through; the test only matches the pattern.
    const std::expected<FrameLine, std::string> keyword =
        parse::shapeLine(LineShape{"k", HeadKind::Keyword, "INFO"});
    REQUIRE(keyword.has_value());
    CHECK(keyword->name == "k");
    REQUIRE(static_cast<bool>(keyword->test));
    CHECK(keyword->test("INFO"));
    CHECK_FALSE(keyword->test("INFOX"));

    const FrameLine open = fromShape(pvOpenShape());
    CHECK(open.name == "pv-open");
    CHECK(open.test("INFO PV 3"));
    CHECK_FALSE(open.test("INFO PV x"));
}

TEST_CASE(
    "gram05_check: add and addTerminal reject malformed lines and leave the framer unchanged") {
    const FrameLine good  = codeLine("x", equalsTo("X"));
    const FrameLine close = codeLine("end", equalsTo("END"));
    const FrameLine any   = codeLine("any", [](std::string_view) { return true; });

    Framer framer;
    REQUIRE(framer.add(FrameKind{"k", good, {any}, close}).has_value());
    REQUIRE(framer.kindCount() == 1U);

    CHECK_FALSE(framer.add(FrameKind{"", good, {}, close}).has_value());
    CHECK_FALSE(framer.add(FrameKind{"k", good, {}, close}).has_value());
    CHECK_FALSE(framer.add(FrameKind{"a", FrameLine{"o", {}}, {}, close}).has_value());
    CHECK_FALSE(framer.add(FrameKind{"b", good, {}, FrameLine{"c", {}}}).has_value());
    CHECK_FALSE(framer.add(FrameKind{"c", good, {FrameLine{"b", {}}}, close}).has_value());
    CHECK_FALSE(framer.add(FrameKind{"d", codeLine("", equalsTo("X")), {}, close}).has_value());
    CHECK_FALSE(framer.add(FrameKind{"e", good, {codeLine("", equalsTo("Y"))}, close}).has_value());
    CHECK(framer.kindCount() == 1U);
    CHECK(framer.kind(1) == nullptr);

    CHECK_FALSE(framer.addTerminal(FrameLine{"t", {}}).has_value());
    CHECK_FALSE(framer.addTerminal(codeLine("", equalsTo("7,7"))).has_value());

    // The rejected terminal was not kept: inside a frame `7,7` is still body.
    CHECK(framer.feed("X") == step(FrameRole::Open));
    CHECK(framer.feed("7,7") == step(FrameRole::Body));
    CHECK(framer.feed("END") == ended(FrameRole::Close, Frame{0, "X", {"7,7"}, "END"}));
}

TEST_CASE("gram05_outside: lines outside any frame are handed back") {
    Framer framer = pvFramer();
    for (std::string_view text : {"MESSAGE hi", "INFO PV DONE", "INFO DEPTH 3", "INFO PV x", ""}) {
        CAPTURE(text);
        CHECK(framer.feed(text) == step(FrameRole::Outside));
        CHECK_FALSE(framer.isOpen());
        CHECK(framer.current() == nullptr);
    }

    Framer empty;
    CHECK(empty.kindCount() == 0U);
    CHECK(empty.kind(0) == nullptr);
    CHECK(empty.feed("INFO PV 1") == step(FrameRole::Outside));
    CHECK(empty.feed("") == step(FrameRole::Outside));
    CHECK_FALSE(empty.isOpen());
    CHECK_FALSE(empty.reset().has_value());
}

TEST_CASE("gram05_pv: an INFO PV block assembles from open, body and DONE") {
    Framer framer = pvFramer();
    CHECK(framer.feed("INFO PV 1") == step(FrameRole::Open));
    CHECK(framer.isOpen());
    CHECK(framer.feed("INFO DEPTH 12") == step(FrameRole::Body));
    REQUIRE(framer.current() != nullptr);
    CHECK(framer.current()->body == std::vector<std::string>{"INFO DEPTH 12"});
    CHECK(framer.feed("INFO BESTLINE h8 i9") == step(FrameRole::Body));
    CHECK(framer.current()->body ==
          std::vector<std::string>{"INFO DEPTH 12", "INFO BESTLINE h8 i9"});

    const FrameStep done = framer.feed("INFO PV DONE");
    const Frame expected{0, "INFO PV 1", {"INFO DEPTH 12", "INFO BESTLINE h8 i9"}, "INFO PV DONE"};
    CHECK(done == ended(FrameRole::Close, expected));
    REQUIRE(done.ended.has_value());
    CHECK(done.ended->complete());
    CHECK_FALSE(framer.isOpen());
    CHECK(framer.current() == nullptr);
}

TEST_CASE("gram05_pv: a non-frame line inside an open frame is outside and the frame stays open") {
    Framer framer = pvFramer();
    CHECK(framer.feed("INFO PV 1") == step(FrameRole::Open));
    CHECK(framer.feed("MESSAGE hi") == step(FrameRole::Outside));
    CHECK(framer.isOpen());
    CHECK(framer.feed("INFO DEPTH 3") == step(FrameRole::Body));
    CHECK(framer.feed("INFO PV DONE") ==
          ended(FrameRole::Close, Frame{0, "INFO PV 1", {"INFO DEPTH 3"}, "INFO PV DONE"}));
}

TEST_CASE("gram05_pv: frames do not nest") {
    Framer framer = pvFramer();
    CHECK(framer.feed("INFO PV 1") == step(FrameRole::Open));
    CHECK(framer.feed("INFO PV 2") == step(FrameRole::Body));
    CHECK(framer.feed("INFO PV DONE") ==
          ended(FrameRole::Close, Frame{0, "INFO PV 1", {"INFO PV 2"}, "INFO PV DONE"}));
}

TEST_CASE("gram05_gtp: a one-line reply closes on the blank line") {
    Framer framer = gtpFramer();
    CHECK(framer.feed("=5 D4") == step(FrameRole::Open));
    const FrameStep one = framer.feed("");
    CHECK(one == ended(FrameRole::Close, Frame{0, "=5 D4", {}, ""}));
    REQUIRE(one.ended.has_value());
    CHECK(parse::readGtpReply(*one.ended) == GtpReply{true, 5, "D4"});

    for (std::string_view header : {"= ", "="}) {
        CAPTURE(header);
        CHECK(framer.feed(header) == step(FrameRole::Open));
        const FrameStep bare = framer.feed("");
        CHECK(bare.role == FrameRole::Close);
        REQUIRE(bare.ended.has_value());
        CHECK(parse::readGtpReply(*bare.ended) == GtpReply{true, std::nullopt, ""});
    }

    CHECK(framer.feed("?3 unknown command") == step(FrameRole::Open));
    const FrameStep failed = framer.feed("");
    REQUIRE(failed.ended.has_value());
    CHECK(parse::readGtpReply(*failed.ended) == GtpReply{false, 3, "unknown command"});
}

TEST_CASE("gram05_gtp: a multi-line reply joins its body like the adapter") {
    Framer framer = gtpFramer();
    CHECK(feedAll(framer, {"=1 a", "b", "c"}) ==
          std::vector<FrameRole>{FrameRole::Open, FrameRole::Body, FrameRole::Body});
    const FrameStep abc = framer.feed("");
    CHECK(abc.role == FrameRole::Close);
    REQUIRE(abc.ended.has_value());
    CHECK(parse::readGtpReply(*abc.ended) == GtpReply{true, 1, "a\nb\nc"});

    CHECK(feedAll(framer, {"=2", "x", "y"}) ==
          std::vector<FrameRole>{FrameRole::Open, FrameRole::Body, FrameRole::Body});
    const FrameStep xy = framer.feed("");
    REQUIRE(xy.ended.has_value());
    CHECK(parse::readGtpReply(*xy.ended) == GtpReply{true, 2, "x\ny"});

    CHECK(framer.feed("=7") == step(FrameRole::Open));
    CHECK(framer.feed("info move D4 visits 3 winrate 0.5") == step(FrameRole::Body));
    CHECK(framer.feed("play D4") == step(FrameRole::Body));
    CHECK(framer.feed("") ==
          ended(FrameRole::Close,
                Frame{0, "=7", {"info move D4 visits 3 winrate 0.5", "play D4"}, ""}));
}

TEST_CASE("gram05_gtp: blanks, nested headers and free text follow today's reading") {
    Framer framer = gtpFramer();
    CHECK(framer.feed("=== x ===") == step(FrameRole::Outside));
    CHECK(framer.feed("") == step(FrameRole::Outside));
    CHECK(framer.feed("banner") == step(FrameRole::Outside));
    CHECK_FALSE(framer.isOpen());

    CHECK(framer.feed("=1") == step(FrameRole::Open));
    CHECK(framer.feed("  ") == step(FrameRole::Body));
    CHECK(framer.feed("=5") == step(FrameRole::Body));
    CHECK(framer.feed("") == ended(FrameRole::Close, Frame{0, "=1", {"  ", "=5"}, ""}));

    CHECK_FALSE(parse::readGtpReply(Frame{0, "hello", {}, ""}).has_value());
    const Frame aborted{0, "=4 a", {"b"}, std::nullopt};
    CHECK_FALSE(aborted.complete());
    CHECK(parse::readGtpReply(aborted) == GtpReply{true, 4, "a\nb"});
}

TEST_CASE("gram05_terminal: a terminal line aborts the open frame and stays outside") {
    for (std::string_view terminal : {"7,7", "SWAP", "ERROR boom"}) {
        CAPTURE(terminal);
        Framer framer = pvFramer();
        CHECK(framer.feed("INFO PV 1") == step(FrameRole::Open));
        CHECK(framer.feed("INFO DEPTH 3") == step(FrameRole::Body));
        const FrameStep cut = framer.feed(terminal);
        CHECK(cut ==
              ended(FrameRole::Outside, Frame{0, "INFO PV 1", {"INFO DEPTH 3"}, std::nullopt}));
        REQUIRE(cut.ended.has_value());
        CHECK_FALSE(cut.ended->complete());
        CHECK_FALSE(framer.isOpen());
        CHECK(framer.feed("INFO PV DONE") == step(FrameRole::Outside));
    }
}

TEST_CASE("gram05_terminal: terminals are tried before close and body, and never open") {
    const FrameLine any = codeLine("any", [](std::string_view) { return true; });

    Framer bodyAll;
    REQUIRE(bodyAll.add(FrameKind{"k", fromShape(pvOpenShape()), {any}, fromShape(pvDoneShape())})
                .has_value());
    REQUIRE(bodyAll.addTerminal(fromShape(moveShape())).has_value());
    CHECK(bodyAll.feed("INFO PV 1") == step(FrameRole::Open));
    CHECK(bodyAll.feed("7,7") ==
          ended(FrameRole::Outside, Frame{0, "INFO PV 1", {}, std::nullopt}));

    Framer closeOnMove;
    REQUIRE(closeOnMove
                .add(FrameKind{"k", fromShape(pvOpenShape()), {}, codeLine("c", equalsTo("7,7"))})
                .has_value());
    REQUIRE(closeOnMove.addTerminal(fromShape(moveShape())).has_value());
    CHECK(closeOnMove.feed("INFO PV 1") == step(FrameRole::Open));
    CHECK(closeOnMove.feed("7,7") ==
          ended(FrameRole::Outside, Frame{0, "INFO PV 1", {}, std::nullopt}));

    Framer openOnMove;
    REQUIRE(
        openOnMove.add(FrameKind{"m", fromShape(moveShape()), {}, codeLine("end", equalsTo("END"))})
            .has_value());
    REQUIRE(openOnMove.addTerminal(fromShape(moveShape())).has_value());
    CHECK(openOnMove.feed("7,7") == step(FrameRole::Outside));
    CHECK_FALSE(openOnMove.isOpen());
}

TEST_CASE("gram05_reset: reset drops an unterminated frame and keeps the kinds") {
    Framer framer = pvFramer();
    CHECK(feedAll(framer, {"INFO PV 1", "INFO DEPTH 3"}) ==
          std::vector<FrameRole>{FrameRole::Open, FrameRole::Body});
    const std::optional<Frame> dropped = framer.reset();
    CHECK(dropped == Frame{0, "INFO PV 1", {"INFO DEPTH 3"}, std::nullopt});
    CHECK_FALSE(framer.isOpen());
    CHECK(framer.feed("INFO DEPTH 4") == step(FrameRole::Outside));
    CHECK_FALSE(framer.reset().has_value());
    CHECK(framer.feed("INFO PV 2") == step(FrameRole::Open));
    CHECK(framer.kindCount() == 1U);
}

TEST_CASE("gram05_lifetime: frames own their text and framer copies are independent") {
    Framer      framer = pvFramer();
    std::string buffer = "INFO PV 1";
    CHECK(framer.feed(buffer) == step(FrameRole::Open));
    buffer = "INFO DEPTH 3";
    CHECK(framer.feed(buffer) == step(FrameRole::Body));
    buffer = "XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX";
    std::optional<FrameStep> done;
    {
        const std::string temporary = "INFO PV DONE";
        done                        = framer.feed(temporary);
    }
    buffer = "YYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYY";
    REQUIRE(done.has_value());
    CHECK(*done ==
          ended(FrameRole::Close, Frame{0, "INFO PV 1", {"INFO DEPTH 3"}, "INFO PV DONE"}));

    Framer original = pvFramer();
    CHECK(feedAll(original, {"INFO PV 1", "INFO DEPTH 3"}) ==
          std::vector<FrameRole>{FrameRole::Open, FrameRole::Body});
    Framer copy = original;
    CHECK(copy.feed("INFO PV DONE") ==
          ended(FrameRole::Close, Frame{0, "INFO PV 1", {"INFO DEPTH 3"}, "INFO PV DONE"}));
    CHECK_FALSE(copy.isOpen());
    CHECK(original.isOpen());
    REQUIRE(original.current() != nullptr);
    CHECK(*original.current() == Frame{0, "INFO PV 1", {"INFO DEPTH 3"}, std::nullopt});
}

TEST_CASE("gram05_kinds: several kinds in one framer report their index; first added wins") {
    Framer framer;
    REQUIRE(framer.add(pvKind()).has_value());
    REQUIRE(framer.add(parse::gtpReplyFrame()).has_value());
    CHECK(framer.kindCount() == 2U);
    REQUIRE(framer.kind(1) != nullptr);
    CHECK(framer.kind(1)->name == "gtp-reply");
    CHECK(framer.kind(2) == nullptr);

    CHECK(framer.feed("=1 ok") == step(FrameRole::Open));
    const FrameStep reply = framer.feed("");
    CHECK(reply.role == FrameRole::Close);
    REQUIRE(reply.ended.has_value());
    CHECK(reply.ended->kind == 1U);

    CHECK(framer.feed("INFO PV 1") == step(FrameRole::Open));
    const FrameStep pv = framer.feed("INFO PV DONE");
    CHECK(pv.role == FrameRole::Close);
    REQUIRE(pv.ended.has_value());
    CHECK(pv.ended->kind == 0U);

    const FrameLine x   = codeLine("x", equalsTo("X"));
    const FrameLine end = codeLine("end", equalsTo("END"));
    Framer          twins;
    REQUIRE(twins.add(FrameKind{"a", x, {}, end}).has_value());
    REQUIRE(twins.add(FrameKind{"b", x, {}, end}).has_value());
    CHECK(twins.feed("X") == step(FrameRole::Open));
    REQUIRE(twins.current() != nullptr);
    CHECK(twins.current()->kind == 0U);
}
