#include <doctest.h>

#include <chrono>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <vector>

#include "gomo/json/json.hpp"

using namespace gomo;
using namespace gomo::json;
using namespace std::chrono_literals;

namespace {

void checkSchemaVersionField(std::string_view jsonText) {
    const auto doc = parse(jsonText);
    REQUIRE(doc.has_value());
    const auto* ver = doc->find("schemaVersion");
    REQUIRE(ver != nullptr);
    CHECK(ver->asInt() == kSchemaVersion);
}

std::map<std::string, Value> allValueAlternatives() {
    return {
        {"flag", true},
        {"count", std::int64_t{-9'000'000'000LL}},
        {"ratio", 2.0},
        {"fraction", 0.375},
        {"name", std::string{"caro \"v3\"\nline2"}},
        {"point", Coord{7, 8}},
        {"stone", Move{Coord{3, 4}, Side::White}},
        {"coords_empty", std::vector<Coord>{}},
        {"coords", std::vector<Coord>{{0, 0}, {14, 9}}},
        {"moves_empty", std::vector<Move>{}},
        {"moves", std::vector<Move>{{{7, 7}, Side::Black}, {{8, 7}, Side::White}}},
        {"eval", Score{Score::Kind::Eval, -42}},
        {"mate", Score{Score::Kind::MateUnknown, 0}},
    };
}

}  // namespace

TEST_CASE("wkr12_codec writer escaping, numbers and reader round-trip") {
    Writer w;
    w.beginObject();
    w.key("null");
    w.nullValue();
    w.field("boolT", true);
    w.field("boolF", false);
    w.field("minInt", std::numeric_limits<std::int64_t>::min());
    w.field("maxInt", std::numeric_limits<std::int64_t>::max());
    w.field("uintVal", std::uint64_t{42});
    w.field("negZero", -0.0);
    w.field("dbl", 123.456789);
    w.field("nan", std::numeric_limits<double>::quiet_NaN());
    w.field("inf", std::numeric_limits<double>::infinity());
    std::string special = "\"\\\b\f\n\r\t";
    special.push_back('\x00');
    special.push_back('\x1f');
    special += "Ti\xE1\xBA\xBFng Vi\xE1\xBB\x87t \xF0\x9F\x98\x80";
    w.field("str", special);
    w.key("arr");
    w.beginArray();
    w.intValue(1);
    w.beginObject();
    w.field("nested", std::string_view{"ok"});
    w.endObject();
    w.endArray();
    w.endObject();

    const std::string text   = std::move(w).take();
    const auto        parsed = parse(text);
    REQUIRE(parsed.has_value());
    REQUIRE(parsed->isObject());

    CHECK(parsed->find("null")->isNull());
    CHECK(parsed->find("boolT")->asBool() == true);
    CHECK(parsed->find("boolF")->asBool() == false);
    CHECK(parsed->find("minInt")->asInt() == std::numeric_limits<std::int64_t>::min());
    CHECK(parsed->find("maxInt")->asInt() == std::numeric_limits<std::int64_t>::max());
    CHECK(parsed->find("uintVal")->asInt() == 42);
    CHECK(parsed->find("negZero")->asDouble() == 0.0);
    CHECK(parsed->find("dbl")->asDouble() == 123.456789);
    CHECK(parsed->find("nan")->isNull());
    CHECK(parsed->find("inf")->isNull());
    CHECK(parsed->find("str")->asString() == special);

    const auto* arr = parsed->find("arr")->asArray();
    REQUIRE(arr != nullptr);
    REQUIRE(arr->size() == 2);
    CHECK((*arr)[0].asInt() == 1);
    CHECK((*arr)[1].find("nested")->asString() == "ok");
}

TEST_CASE("wkr12_codec reader unicode escapes, surrogate pairs and duplicate keys") {
    const auto ok = parse(R"({"bmp":"\u0041\u00e9\u2603","emoji":"\uD83D\uDE00","k":1,"k":2})");
    REQUIRE(ok.has_value());
    CHECK(ok->find("bmp")->asString() == "A\xC3\xA9\xE2\x98\x83");
    CHECK(ok->find("emoji")->asString() == "\xF0\x9F\x98\x80");
    CHECK(ok->find("k")->asInt() == 2);
}

TEST_CASE("wkr12_codec reader rejects malformed JSON and excessive nesting") {
    const std::vector<std::string> badInputs = {
        "",
        "   ",
        "{}",
        "tru",
        "null 1",
        "01",
        "+1",
        "1.",
        "1e",
        "1e+",
        "NaN",
        "Infinity",
        "\"unterminated",
        "\"raw\nnewline\"",
        "\"\\x\"",
        "\"\\u123\"",
        "\"\\uD800\"",
        "\"\\uD800\\u0041\"",
        "\"\\uDC00\"",
        "[1,]",
        "{\"a\":1,}",
        "{1:2}",
        "{\"a\" 1}",
        "[1 2]",
    };
    for (const std::string& input : badInputs) {
        if (input == "{}") continue;
        const auto res = parse(input);
        CHECK_MESSAGE(!res.has_value(), "expected error for: " << input);
        if (!res) CHECK(res.error().code == JsonErrorCode::SyntaxError);
    }

    std::string deep(70, '[');
    deep.append(70, ']');
    const auto tooDeep = parse(deep);
    REQUIRE(!tooDeep.has_value());
    CHECK(tooDeep.error().code == JsonErrorCode::DepthExceeded);
}

TEST_CASE("wkr12_events round-trip every SearchEvent kind with schemaVersion") {
    InfoEvent fullInfo;
    fullInfo.depth              = 14;
    fullInfo.nodes              = 12'345'678'901LL;
    fullInfo.score              = Score{Score::Kind::MateIn, 5};
    fullInfo.elapsed            = 4321ms;
    fullInfo.principalVariation = {{7, 7}, {8, 8}, {7, 8}};
    fullInfo.sideToMove         = Side::White;
    fullInfo.pvCount            = 2;
    fullInfo.candidates         = {
        Candidate{
                    .rank               = 1,
                    .move               = Coord{7, 7},
                    .score              = Score{Score::Kind::MateIn, 5},
                    .visits             = 900'000,
                    .winrate            = 0.75,
                    .drawrate           = 0.05,
                    .principalVariation = {{7, 7}, {8, 8}},
        },
        Candidate{
                    .rank               = 2,
                    .move               = Coord{6, 6},
                    .score              = Score{Score::Kind::MatedUnknown, 0},
                    .visits             = 100'000,
                    .winrate            = 0.25,
                    .drawrate           = std::nullopt,
                    .principalVariation = {{6, 6}},
        },
    };

    UnparsedEvent unparsedWithTokens;
    unparsedWithTokens.line   = "raw 1 2 3 1-5 +M* 7,7 A1 3,4,3 50 0.5 1.25 10ms hello";
    unparsedWithTokens.tokens = {
        lex::GuessedToken{lex::Token{lex::TokenKind::Int, std::int64_t{-5}}, 0, 2},
        lex::GuessedToken{lex::Token{lex::TokenKind::Natural, std::int64_t{7}}, 3, 1},
        lex::GuessedToken{lex::Token{lex::TokenKind::Count, std::int64_t{1000}}, 5, 2},
        lex::GuessedToken{lex::Token{lex::TokenKind::Range, lex::Range{1, 5}}, 8, 3},
        lex::GuessedToken{lex::Token{lex::TokenKind::Range, lex::Range{9, std::nullopt}}, 12, 1},
        lex::GuessedToken{lex::Token{lex::TokenKind::Score, Score{Score::Kind::MateUnknown, 0}}, 14,
                          3},
        lex::GuessedToken{lex::Token{lex::TokenKind::Coord, Coord{7, 7}}, 18, 3},
        lex::GuessedToken{lex::Token{lex::TokenKind::Label, Coord{0, 0}}, 22, 2},
        lex::GuessedToken{
            lex::Token{lex::TokenKind::Move, lex::RelativeMove{Coord{3, 4}, lex::Stone::Wall}}, 25,
            5},
        lex::GuessedToken{lex::Token{lex::TokenKind::PercentRate, 0.5}, 31, 2},
        lex::GuessedToken{lex::Token{lex::TokenKind::UnitRate, 0.25}, 34, 4},
        lex::GuessedToken{lex::Token{lex::TokenKind::Double, 1.25}, 39, 4},
        lex::GuessedToken{lex::Token{lex::TokenKind::Duration, 10ms}, 44, 4},
        lex::GuessedToken{lex::Token{lex::TokenKind::Text, std::string{"hello"}}, 49, 5},
    };

    CustomEvent custom;
    custom.tag = "rapfi.detail";
    for (const auto& [k, v] : allValueAlternatives()) custom.fields.emplace_back(k, v);
    // Preserve duplicate keys in CustomEvent::fields.
    custom.fields.emplace_back("flag", false);

    const std::vector<SearchEvent> events = {
        InfoEvent{},
        fullInfo,
        BestMoveEvent{Coord{7, 8}},
        SwapEvent{},
        PassEvent{},
        ResignEvent{},
        ErrorEvent{"fatal: \"bad\" line\nstop"},
        MessageEvent{"MESSAGE text with \t tab"},
        UnparsedEvent{"plain unparsed line", {}},
        unparsedWithTokens,
        custom,
    };

    for (const SearchEvent& original : events) {
        const std::string encoded = toJson(original, WinratePerspective::SideToMove);
        checkSchemaVersionField(encoded);
        const auto decoded = readSearchEvent(encoded);
        REQUIRE_MESSAGE(decoded.has_value(), "failed to decode: " << encoded);
        CHECK(*decoded == original);

        if (const auto* origUnparsed = std::get_if<UnparsedEvent>(&original)) {
            const auto* decUnparsed = std::get_if<UnparsedEvent>(&*decoded);
            REQUIRE(decUnparsed != nullptr);
            CHECK(decUnparsed->tokens == origUnparsed->tokens);
        }
    }
}

TEST_CASE("wkr12_events InfoEvent emits derived blackView helpers for score and winrate") {
    InfoEvent info;
    info.sideToMove = Side::White;
    info.score      = Score{Score::Kind::Eval, 150};
    info.candidates = {
        Candidate{
            .rank    = 1,
            .move    = Coord{7, 7},
            .score   = Score{Score::Kind::MateIn, 3},
            .winrate = 0.75,
        },
        Candidate{
            .rank    = 2,
            .move    = Coord{8, 8},
            .score   = Score{Score::Kind::MateUnknown, 0},
            .winrate = 0.25,
        },
    };

    const std::string stmJson = toJson(SearchEvent{info}, WinratePerspective::SideToMove);
    const auto        stmDoc  = parse(stmJson);
    REQUIRE(stmDoc.has_value());

    const auto* topBv = stmDoc->find("blackView");
    REQUIRE(topBv != nullptr);
    const auto* topBvScore = topBv->find("score");
    REQUIRE(topBvScore != nullptr);
    CHECK(topBvScore->find("kind")->asString() == "eval");
    CHECK(topBvScore->find("value")->asInt() == -150);

    const auto* cands = stmDoc->find("candidates")->asArray();
    REQUIRE(cands != nullptr);
    REQUIRE(cands->size() == 2);

    const auto* c0Bv = (*cands)[0].find("blackView");
    REQUIRE(c0Bv != nullptr);
    CHECK(c0Bv->find("score")->find("kind")->asString() == "matedIn");
    CHECK(c0Bv->find("score")->find("value")->asInt() == 3);
    CHECK(c0Bv->find("winrate")->asDouble() == doctest::Approx(0.25));

    const auto* c1Bv = (*cands)[1].find("blackView");
    REQUIRE(c1Bv != nullptr);
    CHECK(c1Bv->find("score")->find("kind")->asString() == "matedUnknown");
    CHECK(c1Bv->find("score")->find("value") == nullptr);
    CHECK(c1Bv->find("winrate")->asDouble() == doctest::Approx(0.75));

    // Unknown perspective omits winrate from blackView while keeping blackView.score.
    const auto unkDoc = parse(toJson(SearchEvent{info}, WinratePerspective::Unknown));
    REQUIRE(unkDoc.has_value());
    const auto* unkC0Bv = (*unkDoc->find("candidates")->asArray())[0].find("blackView");
    REQUIRE(unkC0Bv != nullptr);
    CHECK(unkC0Bv->find("score") != nullptr);
    CHECK(unkC0Bv->find("winrate") == nullptr);

    // Tolerant reader ignores unknown additive fields and blackView helpers.
    const auto tolerant = readSearchEvent(
        R"({"schemaVersion":1,"type":"bestMove","coord":{"x":4,"y":5},"futureField":true})");
    REQUIRE(tolerant.has_value());
    CHECK(*tolerant == SearchEvent{BestMoveEvent{Coord{4, 5}}});
}

TEST_CASE("wkr12_events rejects bad schemaVersion and invalid event payloads") {
    const auto badVer = readSearchEvent(R"({"schemaVersion":2,"type":"swap"})");
    REQUIRE(!badVer.has_value());
    CHECK(badVer.error().code == JsonErrorCode::UnsupportedVersion);

    const auto badVerType = readSearchEvent(R"({"schemaVersion":"1","type":"swap"})");
    REQUIRE(!badVerType.has_value());
    CHECK(badVerType.error().code == JsonErrorCode::TypeMismatch);

    const auto badType = readSearchEvent(R"({"schemaVersion":1,"type":"unknownEvent"})");
    REQUIRE(!badType.has_value());
    CHECK(badType.error().code == JsonErrorCode::InvalidValue);

    const auto missingCoord = readSearchEvent(R"({"schemaVersion":1,"type":"bestMove"})");
    REQUIRE(!missingCoord.has_value());
    CHECK(missingCoord.error().code == JsonErrorCode::MissingField);
}

TEST_CASE("wkr12_types round-trip Rules, Position, Limits, Capabilities, EngineInfo, ApiResult") {
    // Rules
    Rules rules;
    rules.board      = BoardRule::Renju;
    rules.opening    = OpeningRule::Swap2;
    rules.maxMoves   = 225;
    rules.extensions = allValueAlternatives();

    const std::string rulesJson = toJson(rules);
    checkSchemaVersionField(rulesJson);
    const auto decodedRules = readRules(rulesJson);
    REQUIRE(decodedRules.has_value());
    CHECK(*decodedRules == rules);

    const auto defaultRules = readRules(toJson(Rules{}));
    REQUIRE(defaultRules.has_value());
    CHECK(*defaultRules == Rules{});

    // Position (rectangular + full layout + moves)
    BoardLayout layout;
    layout.torus      = true;
    layout.blocked    = {{0, 0}, {14, 9}};
    layout.portals    = {{{1, 1}, {13, 8}}, {{2, 2}, {12, 7}}};
    layout.extensions = {{"zone", std::string{"center"}}, {"limit", std::int64_t{3}}};
    auto pos          = Position::create(15, 10, layout);
    REQUIRE(pos.has_value());
    REQUIRE(pos->play({7, 5}).has_value());
    REQUIRE(pos->play({8, 5}).has_value());
    REQUIRE(pos->play({7, 6}).has_value());

    const std::string posJson = toJson(*pos);
    checkSchemaVersionField(posJson);
    const auto decodedPos = readPosition(posJson);
    REQUIRE(decodedPos.has_value());
    CHECK(*decodedPos == *pos);

    const auto minimalPos = readPosition(R"({"width":15,"height":15,"moves":[{"x":7,"y":7}]})");
    REQUIRE(minimalPos.has_value());
    CHECK(minimalPos->moves().size() == 1);
    CHECK(minimalPos->moves()[0] == Move{Coord{7, 7}, Side::Black});

    // Limits
    Limits limits;
    limits.turnTime  = 5000ms;
    limits.matchTime = 60000ms;
    limits.maxDepth  = 24;
    limits.maxNodes  = 10'000'000'000LL;

    const std::string limitsJson = toJson(limits);
    checkSchemaVersionField(limitsJson);
    const auto decodedLimits = readLimits(limitsJson);
    REQUIRE(decodedLimits.has_value());
    CHECK(*decodedLimits == limits);

    const auto emptyLimits = readLimits(toJson(Limits{}));
    REQUIRE(emptyLimits.has_value());
    CHECK(*emptyLimits == Limits{});

    // Capabilities
    Capabilities caps;
    caps.canStop             = true;
    caps.blocksHost          = false;
    caps.enforceableDeadline = true;
    caps.rectangularBoards   = true;
    caps.maxMultiPv          = 5;
    caps.analysisCommand     = true;

    const std::string capsJson = toJson(caps);
    checkSchemaVersionField(capsJson);
    const auto decodedCaps = readCapabilities(capsJson);
    REQUIRE(decodedCaps.has_value());
    CHECK(*decodedCaps == caps);

    // EngineInfo
    EngineInfo        info{"Rapfi", "0.44.01", "Rapfi developers"};
    const std::string infoJson = toJson(info);
    checkSchemaVersionField(infoJson);
    const auto decodedInfo = readEngineInfo(infoJson);
    REQUIRE(decodedInfo.has_value());
    CHECK(*decodedInfo == info);

    // ApiResult
    const std::vector<ApiResult> results = {
        ApiResult{true, ResultCode::Ok, ""},
        ApiResult{false, resultCodeFor(EngineError::Unsupported), "unsupported rule"},
        ApiResult{false, resultCodeFor(EngineError::Busy), "search running"},
        ApiResult{false, resultCodeFor(EngineError::NotReady), "engine desynced"},
        ApiResult{false, resultCodeFor(EngineError::TransportFailed), "write failed"},
        ApiResult{false, ResultCode::InvalidJson, "syntax error"},
        ApiResult{false, ResultCode::InvalidHandle, "null handle"},
        ApiResult{false, ResultCode::InvalidProfile, "bad profile"},
    };
    for (const ApiResult& r : results) {
        const std::string rJson = toJson(r);
        checkSchemaVersionField(rJson);
        const auto dec = readApiResult(rJson);
        REQUIRE(dec.has_value());
        CHECK(*dec == r);
    }

    CHECK(toString(EngineState::Ready) == "ready");
    CHECK(toString(EngineState::Busy) == "busy");
    CHECK(toString(EngineState::Desynced) == "desynced");
    CHECK(toString(EngineState::Closed) == "closed");
    CHECK(toString(StopResult::Sent) == "sent");
    CHECK(toString(StopResult::Unsupported) == "unsupported");

    // Options (tagged round-trip + plain JS input)
    const auto        opts     = allValueAlternatives();
    const std::string optsJson = toJsonOptions(opts);
    checkSchemaVersionField(optsJson);
    const auto decodedOpts = readOptions(optsJson);
    REQUIRE(decodedOpts.has_value());
    CHECK(*decodedOpts == opts);

    const auto plainOpts = readOptions(
        R"({"schemaVersion":1,"options":{"pvCount":3,"strength":100,"enabled":true,)"
        R"("ratio":0.5,"mode":"fast","rootExclusions":[{"x":7,"y":7},{"x":8,"y":8}]}})");
    REQUIRE(plainOpts.has_value());
    CHECK(plainOpts->at("pvCount") == Value{std::int64_t{3}});
    CHECK(plainOpts->at("enabled") == Value{true});
    CHECK(plainOpts->at("ratio") == Value{0.5});
    CHECK(plainOpts->at("mode") == Value{std::string{"fast"}});
    CHECK(plainOpts->at("rootExclusions") == Value{std::vector<Coord>{{7, 7}, {8, 8}}});
}

TEST_CASE("wkr12_types rejects invalid Rules, Position, Capabilities and schemaVersion") {
    CHECK(readRules(R"({"maxMoves":0})").error().code == JsonErrorCode::InvalidValue);
    CHECK(readRules(R"({"board":"chess"})").error().code == JsonErrorCode::InvalidValue);
    CHECK(readRules(R"({"schemaVersion":99})").error().code == JsonErrorCode::UnsupportedVersion);

    CHECK(readPosition(R"({"width":0,"height":15})").error().code == JsonErrorCode::InvalidValue);
    CHECK(readPosition(R"({"width":15,"height":15,"moves":[{"x":15,"y":0}]})").error().code ==
          JsonErrorCode::InvalidValue);
    CHECK(readPosition(R"({"width":15,"height":15,"layout":{"blocked":[{"x":7,"y":7}]},)"
                       R"("moves":[{"x":7,"y":7}]})")
              .error()
              .code == JsonErrorCode::InvalidValue);
    CHECK(readPosition(R"({"width":15,"height":15,"moves":[{"x":7,"y":7},{"x":7,"y":7}]})")
              .error()
              .code == JsonErrorCode::InvalidValue);
    CHECK(readPosition(R"({"width":15,"height":15,"moves":[{"x":7,"y":7,"side":"white"}]})")
              .error()
              .code == JsonErrorCode::InvalidValue);

    CHECK(readCapabilities(R"({"maxMultiPv":-1})").error().code == JsonErrorCode::InvalidValue);
    CHECK(readCapabilities(R"({"canStop":"yes"})").error().code == JsonErrorCode::TypeMismatch);
    CHECK(readLimits(R"({"schemaVersion":2})").error().code == JsonErrorCode::UnsupportedVersion);
}
