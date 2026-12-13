#include "gomo/json/schema.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "gomo/json/reader.hpp"
#include "gomo/json/writer.hpp"

namespace gomo::json {

ResultCode resultCodeFor(EngineError error) noexcept {
    switch (error) {
    case EngineError::Unsupported: return ResultCode::Unsupported;
    case EngineError::Busy: return ResultCode::Busy;
    case EngineError::NotReady: return ResultCode::NotReady;
    case EngineError::TransportFailed: return ResultCode::TransportFailed;
    }
    return ResultCode::NotReady;
}

std::string_view toString(EngineState state) noexcept {
    switch (state) {
    case EngineState::Ready: return "ready";
    case EngineState::Busy: return "busy";
    case EngineState::Desynced: return "desynced";
    case EngineState::Closed: return "closed";
    }
    return "closed";
}

std::string_view toString(StopResult result) noexcept {
    switch (result) {
    case StopResult::Sent: return "sent";
    case StopResult::Unsupported: return "unsupported";
    }
    return "unsupported";
}

std::string_view toString(ResultCode code) noexcept {
    switch (code) {
    case ResultCode::Ok: return "ok";
    case ResultCode::Unsupported: return "unsupported";
    case ResultCode::Busy: return "busy";
    case ResultCode::NotReady: return "notReady";
    case ResultCode::TransportFailed: return "transportFailed";
    case ResultCode::InvalidJson: return "invalidJson";
    case ResultCode::InvalidHandle: return "invalidHandle";
    case ResultCode::InvalidProfile: return "invalidProfile";
    case ResultCode::InvalidValue: return "invalidValue";
    }
    return "invalidJson";
}

namespace {

std::unexpected<JsonError> fail(JsonErrorCode code, std::string message) {
    return std::unexpected(JsonError{code, 0, std::move(message)});
}

std::string_view sideName(Side side) noexcept { return side == Side::Black ? "black" : "white"; }

std::expected<Side, JsonError> parseSide(const JsonValue& v, std::string_view field) {
    const auto text = v.asString();
    if (!text) return fail(JsonErrorCode::TypeMismatch, std::string{field} + " must be a string");
    if (*text == "black") return Side::Black;
    if (*text == "white") return Side::White;
    return fail(JsonErrorCode::InvalidValue, std::string{field} + " must be 'black' or 'white'");
}

std::string_view boardRuleName(BoardRule rule) noexcept {
    switch (rule) {
    case BoardRule::Freestyle: return "freestyle";
    case BoardRule::Standard: return "standard";
    case BoardRule::Renju: return "renju";
    }
    return "freestyle";
}

std::string_view openingRuleName(OpeningRule rule) noexcept {
    switch (rule) {
    case OpeningRule::FreeOpen: return "free";
    case OpeningRule::Swap1: return "swap1";
    case OpeningRule::Swap2: return "swap2";
    }
    return "free";
}

std::string_view scoreKindName(Score::Kind kind) noexcept {
    switch (kind) {
    case Score::Kind::Eval: return "eval";
    case Score::Kind::MateIn: return "mateIn";
    case Score::Kind::MatedIn: return "matedIn";
    case Score::Kind::MateUnknown: return "mateUnknown";
    case Score::Kind::MatedUnknown: return "matedUnknown";
    }
    return "eval";
}

std::string_view tokenKindName(lex::TokenKind kind) noexcept {
    switch (kind) {
    case lex::TokenKind::Int: return "int";
    case lex::TokenKind::Natural: return "natural";
    case lex::TokenKind::Count: return "count";
    case lex::TokenKind::Range: return "range";
    case lex::TokenKind::Score: return "score";
    case lex::TokenKind::Coord: return "coord";
    case lex::TokenKind::Label: return "label";
    case lex::TokenKind::Move: return "move";
    case lex::TokenKind::PercentRate: return "percentRate";
    case lex::TokenKind::UnitRate: return "unitRate";
    case lex::TokenKind::Double: return "double";
    case lex::TokenKind::Duration: return "duration";
    case lex::TokenKind::Text: return "text";
    }
    return "text";
}

std::string_view stoneName(lex::Stone stone) noexcept {
    switch (stone) {
    case lex::Stone::Own: return "own";
    case lex::Stone::Opponent: return "opponent";
    case lex::Stone::Wall: return "wall";
    }
    return "own";
}

std::expected<int, JsonError> asInt32(const JsonValue& v, std::string_view field) {
    const auto num = v.asInt();
    if (!num) return fail(JsonErrorCode::TypeMismatch, std::string{field} + " must be an integer");
    if (*num < std::numeric_limits<int>::min() || *num > std::numeric_limits<int>::max()) {
        return fail(JsonErrorCode::InvalidValue, std::string{field} + " is out of int range");
    }
    return static_cast<int>(*num);
}

std::expected<std::int64_t, JsonError> asInt64(const JsonValue& v, std::string_view field) {
    const auto num = v.asInt();
    if (!num) return fail(JsonErrorCode::TypeMismatch, std::string{field} + " must be an integer");
    return *num;
}

std::expected<double, JsonError> asFiniteDouble(const JsonValue& v, std::string_view field) {
    const auto num = v.asDouble();
    if (!num) return fail(JsonErrorCode::TypeMismatch, std::string{field} + " must be a number");
    if (!std::isfinite(*num)) {
        return fail(JsonErrorCode::InvalidValue, std::string{field} + " must be finite");
    }
    return *num;
}

std::expected<void, JsonError> checkSchemaVersion(const JsonValue& root) {
    if (!root.isObject()) return fail(JsonErrorCode::TypeMismatch, "root document must be object");
    if (const auto* ver = root.find("schemaVersion")) {
        const auto num = ver->asInt();
        if (!num) { return fail(JsonErrorCode::TypeMismatch, "schemaVersion must be an integer"); }
        if (*num != kSchemaVersion) {
            return fail(JsonErrorCode::UnsupportedVersion, "unsupported schemaVersion");
        }
    }
    return {};
}

// --- Writers ---

void writeCoord(Writer& w, Coord c) {
    w.beginObject();
    w.field("x", static_cast<std::int64_t>(c.x));
    w.field("y", static_cast<std::int64_t>(c.y));
    w.endObject();
}

void writeMove(Writer& w, Move m) {
    w.beginObject();
    w.field("x", static_cast<std::int64_t>(m.coord.x));
    w.field("y", static_cast<std::int64_t>(m.coord.y));
    w.field("side", sideName(m.side));
    w.endObject();
}

void writeScore(Writer& w, Score score) {
    w.beginObject();
    w.field("kind", scoreKindName(score.kind));
    if (score.kind != Score::Kind::MateUnknown && score.kind != Score::Kind::MatedUnknown) {
        w.field("value", static_cast<std::int64_t>(score.value));
    }
    w.endObject();
}

void writeCoordArray(Writer& w, const std::vector<Coord>& coords) {
    w.beginArray();
    for (const Coord c : coords) writeCoord(w, c);
    w.endArray();
}

void writeTaggedValueBody(Writer& w, const Value& value) {
    if (const auto* v = std::get_if<bool>(&value)) {
        w.field("type", std::string_view{"bool"});
        w.field("value", *v);
    } else if (const auto* i = std::get_if<std::int64_t>(&value)) {
        w.field("type", std::string_view{"int"});
        w.field("value", *i);
    } else if (const auto* d = std::get_if<double>(&value)) {
        w.field("type", std::string_view{"double"});
        w.field("value", *d);
    } else if (const auto* s = std::get_if<std::string>(&value)) {
        w.field("type", std::string_view{"string"});
        w.field("value", std::string_view{*s});
    } else if (const auto* c = std::get_if<Coord>(&value)) {
        w.field("type", std::string_view{"coord"});
        w.key("value");
        writeCoord(w, *c);
    } else if (const auto* m = std::get_if<Move>(&value)) {
        w.field("type", std::string_view{"move"});
        w.key("value");
        writeMove(w, *m);
    } else if (const auto* cs = std::get_if<std::vector<Coord>>(&value)) {
        w.field("type", std::string_view{"coords"});
        w.key("value");
        writeCoordArray(w, *cs);
    } else if (const auto* ms = std::get_if<std::vector<Move>>(&value)) {
        w.field("type", std::string_view{"moves"});
        w.key("value");
        w.beginArray();
        for (const Move mItem : *ms) writeMove(w, mItem);
        w.endArray();
    } else if (const auto* sc = std::get_if<Score>(&value)) {
        w.field("type", std::string_view{"score"});
        w.key("value");
        writeScore(w, *sc);
    }
}

void writeTaggedValue(Writer& w, const Value& value) {
    w.beginObject();
    writeTaggedValueBody(w, value);
    w.endObject();
}

void writeValueMap(Writer& w, const std::map<std::string, Value>& map) {
    w.beginObject();
    for (const auto& [k, v] : map) {
        w.key(k);
        writeTaggedValue(w, v);
    }
    w.endObject();
}

void writeGuessedToken(Writer& w, const lex::GuessedToken& gt) {
    w.beginObject();
    w.field("kind", tokenKindName(gt.token.kind));
    w.key("value");
    if (const auto* i = std::get_if<std::int64_t>(&gt.token.value)) {
        w.intValue(*i);
    } else if (const auto* d = std::get_if<double>(&gt.token.value)) {
        w.doubleValue(*d);
    } else if (const auto* dur = std::get_if<std::chrono::milliseconds>(&gt.token.value)) {
        w.intValue(dur->count());
    } else if (const auto* range = std::get_if<lex::Range>(&gt.token.value)) {
        w.beginObject();
        w.field("low", static_cast<std::int64_t>(range->low));
        if (range->high) w.field("high", static_cast<std::int64_t>(*range->high));
        w.endObject();
    } else if (const auto* sc = std::get_if<Score>(&gt.token.value)) {
        writeScore(w, *sc);
    } else if (const auto* c = std::get_if<Coord>(&gt.token.value)) {
        writeCoord(w, *c);
    } else if (const auto* rm = std::get_if<lex::RelativeMove>(&gt.token.value)) {
        w.beginObject();
        w.key("coord");
        writeCoord(w, rm->coord);
        w.field("stone", stoneName(rm->stone));
        w.endObject();
    } else if (const auto* s = std::get_if<std::string>(&gt.token.value)) {
        w.stringValue(*s);
    } else {
        w.nullValue();
    }
    w.field("column", static_cast<std::uint64_t>(gt.column));
    w.field("length", static_cast<std::uint64_t>(gt.length));
    w.endObject();
}

void writeCandidate(Writer& w, const Candidate& c, std::optional<Side> sideToMove,
                    WinratePerspective perspective) {
    w.beginObject();
    if (c.rank) w.field("rank", static_cast<std::int64_t>(*c.rank));
    if (c.move) {
        w.key("move");
        writeCoord(w, *c.move);
    }
    if (c.score) {
        w.key("score");
        writeScore(w, *c.score);
    }
    if (c.visits) w.field("visits", *c.visits);
    if (c.winrate) w.field("winrate", *c.winrate);
    if (c.drawrate) w.field("drawrate", *c.drawrate);
    if (!c.principalVariation.empty()) {
        w.key("principalVariation");
        writeCoordArray(w, c.principalVariation);
    }
    const std::optional<Score> bvScore =
        (c.score && sideToMove) ? std::optional<Score>{blackView(*c.score, *sideToMove)}
                                : std::nullopt;
    const std::optional<double> bvWinrate =
        c.winrate ? blackView(*c.winrate, sideToMove, perspective) : std::nullopt;
    if (bvScore || bvWinrate) {
        w.key("blackView");
        w.beginObject();
        if (bvScore) {
            w.key("score");
            writeScore(w, *bvScore);
        }
        if (bvWinrate) w.field("winrate", *bvWinrate);
        w.endObject();
    }
    w.endObject();
}

// --- Readers ---

std::expected<Coord, JsonError> decodeCoord(const JsonValue& v, std::string_view field) {
    if (!v.isObject()) return fail(JsonErrorCode::TypeMismatch, std::string{field} + " not object");
    const auto* xVal = v.find("x");
    const auto* yVal = v.find("y");
    if (!xVal || !yVal) {
        return fail(JsonErrorCode::MissingField, std::string{field} + " requires x and y");
    }
    const auto x = asInt32(*xVal, "x");
    if (!x) return std::unexpected(x.error());
    const auto y = asInt32(*yVal, "y");
    if (!y) return std::unexpected(y.error());
    return Coord{*x, *y};
}

std::expected<Move, JsonError> decodeMove(const JsonValue& v, std::string_view field) {
    const auto coord = decodeCoord(v, field);
    if (!coord) return std::unexpected(coord.error());
    const auto* sideVal = v.find("side");
    if (!sideVal) return fail(JsonErrorCode::MissingField, std::string{field} + " requires side");
    const auto side = parseSide(*sideVal, "side");
    if (!side) return std::unexpected(side.error());
    return Move{*coord, *side};
}

std::expected<Score, JsonError> decodeScore(const JsonValue& v, std::string_view field) {
    if (!v.isObject()) return fail(JsonErrorCode::TypeMismatch, std::string{field} + " not object");
    const auto* kindVal = v.find("kind");
    if (!kindVal) return fail(JsonErrorCode::MissingField, std::string{field} + " requires kind");
    const auto kindStr = kindVal->asString();
    if (!kindStr) return fail(JsonErrorCode::TypeMismatch, "score.kind must be a string");

    Score::Kind kind = Score::Kind::Eval;
    if (*kindStr == "eval") {
        kind = Score::Kind::Eval;
    } else if (*kindStr == "mateIn") {
        kind = Score::Kind::MateIn;
    } else if (*kindStr == "matedIn") {
        kind = Score::Kind::MatedIn;
    } else if (*kindStr == "mateUnknown") {
        return Score{Score::Kind::MateUnknown, 0};
    } else if (*kindStr == "matedUnknown") {
        return Score{Score::Kind::MatedUnknown, 0};
    } else {
        return fail(JsonErrorCode::InvalidValue, "unknown score.kind");
    }

    const auto* val = v.find("value");
    if (!val) return fail(JsonErrorCode::MissingField, "score requires value");
    const auto num = asInt32(*val, "score.value");
    if (!num) return std::unexpected(num.error());
    return Score{kind, *num};
}

std::expected<std::vector<Coord>, JsonError> decodeCoordArray(const JsonValue& v,
                                                              std::string_view field) {
    const auto* arr = v.asArray();
    if (!arr) return fail(JsonErrorCode::TypeMismatch, std::string{field} + " must be an array");
    std::vector<Coord> out;
    out.reserve(arr->size());
    for (const JsonValue& item : *arr) {
        const auto c = decodeCoord(item, field);
        if (!c) return std::unexpected(c.error());
        out.push_back(*c);
    }
    return out;
}

std::expected<std::vector<Move>, JsonError> decodeMoveArray(const JsonValue& v,
                                                            std::string_view field) {
    const auto* arr = v.asArray();
    if (!arr) return fail(JsonErrorCode::TypeMismatch, std::string{field} + " must be an array");
    std::vector<Move> out;
    out.reserve(arr->size());
    for (const JsonValue& item : *arr) {
        const auto m = decodeMove(item, field);
        if (!m) return std::unexpected(m.error());
        out.push_back(*m);
    }
    return out;
}

std::expected<Value, JsonError> decodeTaggedValue(std::string_view typeName,
                                                  const JsonValue& payload) {
    if (typeName == "bool") {
        const auto b = payload.asBool();
        if (!b) return fail(JsonErrorCode::TypeMismatch, "bool value expected");
        return Value{*b};
    }
    if (typeName == "int") {
        const auto i = asInt64(payload, "value");
        if (!i) return std::unexpected(i.error());
        return Value{*i};
    }
    if (typeName == "double") {
        const auto d = asFiniteDouble(payload, "value");
        if (!d) return std::unexpected(d.error());
        return Value{*d};
    }
    if (typeName == "string") {
        const auto s = payload.asString();
        if (!s) return fail(JsonErrorCode::TypeMismatch, "string value expected");
        return Value{std::string{*s}};
    }
    if (typeName == "coord") {
        const auto c = decodeCoord(payload, "value");
        if (!c) return std::unexpected(c.error());
        return Value{*c};
    }
    if (typeName == "move") {
        const auto m = decodeMove(payload, "value");
        if (!m) return std::unexpected(m.error());
        return Value{*m};
    }
    if (typeName == "coords") {
        auto cs = decodeCoordArray(payload, "value");
        if (!cs) return std::unexpected(cs.error());
        return Value{std::move(*cs)};
    }
    if (typeName == "moves") {
        auto ms = decodeMoveArray(payload, "value");
        if (!ms) return std::unexpected(ms.error());
        return Value{std::move(*ms)};
    }
    if (typeName == "score") {
        const auto sc = decodeScore(payload, "value");
        if (!sc) return std::unexpected(sc.error());
        return Value{*sc};
    }
    return fail(JsonErrorCode::InvalidValue, "unknown Value type");
}

std::expected<Value, JsonError> decodeValue(const JsonValue& v) {
    if (const auto b = v.asBool()) return Value{*b};
    if (const auto i = v.asInt()) return Value{*i};
    if (v.isDouble()) {
        const auto d = asFiniteDouble(v, "value");
        if (!d) return std::unexpected(d.error());
        return Value{*d};
    }
    if (const auto s = v.asString()) return Value{std::string{*s}};
    if (const auto* arr = v.asArray()) {
        if (arr->empty()) return Value{std::vector<Coord>{}};
        if ((*arr)[0].isObject() && (*arr)[0].find("side") != nullptr) {
            auto ms = decodeMoveArray(v, "value");
            if (!ms) return std::unexpected(ms.error());
            return Value{std::move(*ms)};
        }
        auto cs = decodeCoordArray(v, "value");
        if (!cs) return std::unexpected(cs.error());
        return Value{std::move(*cs)};
    }
    if (v.isObject()) {
        if (const auto* typeVal = v.find("type")) {
            const auto typeName = typeVal->asString();
            if (!typeName) {
                return fail(JsonErrorCode::TypeMismatch, "value.type must be a string");
            }
            const auto* payload = v.find("value");
            if (!payload) return fail(JsonErrorCode::MissingField, "tagged value requires value");
            return decodeTaggedValue(*typeName, *payload);
        }
        if (v.find("kind") != nullptr) {
            const auto sc = decodeScore(v, "value");
            if (!sc) return std::unexpected(sc.error());
            return Value{*sc};
        }
        if (v.find("x") != nullptr && v.find("y") != nullptr) {
            if (v.find("side") != nullptr) {
                const auto m = decodeMove(v, "value");
                if (!m) return std::unexpected(m.error());
                return Value{*m};
            }
            const auto c = decodeCoord(v, "value");
            if (!c) return std::unexpected(c.error());
            return Value{*c};
        }
    }
    return fail(JsonErrorCode::TypeMismatch, "unsupported JSON value for gomo::Value");
}

std::expected<std::map<std::string, Value>, JsonError> decodeValueMap(const JsonValue& v,
                                                                      std::string_view field) {
    const auto* obj = v.asObject();
    if (!obj) return fail(JsonErrorCode::TypeMismatch, std::string{field} + " must be an object");
    std::map<std::string, Value> out;
    for (const auto& [k, val] : *obj) {
        auto decoded = decodeValue(val);
        if (!decoded) return std::unexpected(decoded.error());
        out.insert_or_assign(k, std::move(*decoded));
    }
    return out;
}

std::expected<lex::TokenKind, JsonError> parseTokenKind(std::string_view name) {
    if (name == "int") return lex::TokenKind::Int;
    if (name == "natural") return lex::TokenKind::Natural;
    if (name == "count") return lex::TokenKind::Count;
    if (name == "range") return lex::TokenKind::Range;
    if (name == "score") return lex::TokenKind::Score;
    if (name == "coord") return lex::TokenKind::Coord;
    if (name == "label") return lex::TokenKind::Label;
    if (name == "move") return lex::TokenKind::Move;
    if (name == "percentRate") return lex::TokenKind::PercentRate;
    if (name == "unitRate") return lex::TokenKind::UnitRate;
    if (name == "double") return lex::TokenKind::Double;
    if (name == "duration") return lex::TokenKind::Duration;
    if (name == "text") return lex::TokenKind::Text;
    return fail(JsonErrorCode::InvalidValue, "unknown token kind");
}

std::expected<lex::GuessedToken, JsonError> decodeGuessedToken(const JsonValue& v) {
    if (!v.isObject()) return fail(JsonErrorCode::TypeMismatch, "token must be an object");
    const auto* kindVal   = v.find("kind");
    const auto* valueVal  = v.find("value");
    const auto* columnVal = v.find("column");
    const auto* lengthVal = v.find("length");
    if (!kindVal || !valueVal || !columnVal || !lengthVal) {
        return fail(JsonErrorCode::MissingField, "token requires kind, value, column, length");
    }
    const auto kindStr = kindVal->asString();
    if (!kindStr) return fail(JsonErrorCode::TypeMismatch, "token.kind must be a string");
    const auto kind = parseTokenKind(*kindStr);
    if (!kind) return std::unexpected(kind.error());

    const auto col = asInt64(*columnVal, "token.column");
    if (!col || *col < 0) return fail(JsonErrorCode::InvalidValue, "token.column must be >= 0");
    const auto len = asInt64(*lengthVal, "token.length");
    if (!len || *len < 0) return fail(JsonErrorCode::InvalidValue, "token.length must be >= 0");

    lex::Token token{*kind, std::string{}};
    switch (*kind) {
    case lex::TokenKind::Int:
    case lex::TokenKind::Natural:
    case lex::TokenKind::Count: {
        const auto i = asInt64(*valueVal, "token.value");
        if (!i) return std::unexpected(i.error());
        token.value = *i;
        break;
    }
    case lex::TokenKind::PercentRate:
    case lex::TokenKind::UnitRate:
    case lex::TokenKind::Double: {
        const auto d = asFiniteDouble(*valueVal, "token.value");
        if (!d) return std::unexpected(d.error());
        token.value = *d;
        break;
    }
    case lex::TokenKind::Duration: {
        const auto ms = asInt64(*valueVal, "token.value");
        if (!ms) return std::unexpected(ms.error());
        token.value = std::chrono::milliseconds{*ms};
        break;
    }
    case lex::TokenKind::Range: {
        if (!valueVal->isObject()) {
            return fail(JsonErrorCode::TypeMismatch, "range token value must be an object");
        }
        const auto* lowVal = valueVal->find("low");
        if (!lowVal) return fail(JsonErrorCode::MissingField, "range requires low");
        const auto low = asInt32(*lowVal, "range.low");
        if (!low) return std::unexpected(low.error());
        lex::Range range{*low, std::nullopt};
        if (const auto* highVal = valueVal->find("high")) {
            const auto high = asInt32(*highVal, "range.high");
            if (!high) return std::unexpected(high.error());
            range.high = *high;
        }
        token.value = range;
        break;
    }
    case lex::TokenKind::Score: {
        const auto sc = decodeScore(*valueVal, "token.value");
        if (!sc) return std::unexpected(sc.error());
        token.value = *sc;
        break;
    }
    case lex::TokenKind::Coord:
    case lex::TokenKind::Label: {
        const auto c = decodeCoord(*valueVal, "token.value");
        if (!c) return std::unexpected(c.error());
        token.value = *c;
        break;
    }
    case lex::TokenKind::Move: {
        if (!valueVal->isObject()) {
            return fail(JsonErrorCode::TypeMismatch, "move token value must be an object");
        }
        const auto* coordVal = valueVal->find("coord");
        const auto* stoneVal = valueVal->find("stone");
        if (!coordVal || !stoneVal) {
            return fail(JsonErrorCode::MissingField, "move token requires coord and stone");
        }
        const auto c = decodeCoord(*coordVal, "token.value.coord");
        if (!c) return std::unexpected(c.error());
        const auto stoneStr = stoneVal->asString();
        if (!stoneStr) return fail(JsonErrorCode::TypeMismatch, "stone must be a string");
        lex::Stone stone = lex::Stone::Own;
        if (*stoneStr == "own") {
            stone = lex::Stone::Own;
        } else if (*stoneStr == "opponent") {
            stone = lex::Stone::Opponent;
        } else if (*stoneStr == "wall") {
            stone = lex::Stone::Wall;
        } else {
            return fail(JsonErrorCode::InvalidValue, "unknown stone value");
        }
        token.value = lex::RelativeMove{*c, stone};
        break;
    }
    case lex::TokenKind::Text: {
        const auto s = valueVal->asString();
        if (!s) return fail(JsonErrorCode::TypeMismatch, "text token value must be a string");
        token.value = std::string{*s};
        break;
    }
    }

    return lex::GuessedToken{std::move(token), static_cast<std::size_t>(*col),
                             static_cast<std::size_t>(*len)};
}

std::expected<Candidate, JsonError> decodeCandidate(const JsonValue& v) {
    if (!v.isObject()) return fail(JsonErrorCode::TypeMismatch, "candidate must be an object");
    Candidate out;
    if (const auto* rankVal = v.find("rank")) {
        const auto rank = asInt32(*rankVal, "candidate.rank");
        if (!rank) return std::unexpected(rank.error());
        out.rank = *rank;
    }
    if (const auto* moveVal = v.find("move")) {
        const auto c = decodeCoord(*moveVal, "candidate.move");
        if (!c) return std::unexpected(c.error());
        out.move = *c;
    }
    if (const auto* scoreVal = v.find("score")) {
        const auto sc = decodeScore(*scoreVal, "candidate.score");
        if (!sc) return std::unexpected(sc.error());
        out.score = *sc;
    }
    if (const auto* visitsVal = v.find("visits")) {
        const auto visits = asInt64(*visitsVal, "candidate.visits");
        if (!visits) return std::unexpected(visits.error());
        out.visits = *visits;
    }
    if (const auto* winrateVal = v.find("winrate")) {
        const auto wr = asFiniteDouble(*winrateVal, "candidate.winrate");
        if (!wr) return std::unexpected(wr.error());
        out.winrate = *wr;
    }
    if (const auto* drawrateVal = v.find("drawrate")) {
        const auto dr = asFiniteDouble(*drawrateVal, "candidate.drawrate");
        if (!dr) return std::unexpected(dr.error());
        out.drawrate = *dr;
    }
    if (const auto* pvVal = v.find("principalVariation")) {
        auto pv = decodeCoordArray(*pvVal, "candidate.principalVariation");
        if (!pv) return std::unexpected(pv.error());
        out.principalVariation = std::move(*pv);
    }
    return out;
}

std::expected<InfoEvent, JsonError> decodeInfoEvent(const JsonValue& root) {
    InfoEvent out;
    if (const auto* depthVal = root.find("depth")) {
        const auto depth = asInt32(*depthVal, "depth");
        if (!depth) return std::unexpected(depth.error());
        out.depth = *depth;
    }
    if (const auto* nodesVal = root.find("nodes")) {
        const auto nodes = asInt64(*nodesVal, "nodes");
        if (!nodes) return std::unexpected(nodes.error());
        out.nodes = *nodes;
    }
    if (const auto* scoreVal = root.find("score")) {
        const auto sc = decodeScore(*scoreVal, "score");
        if (!sc) return std::unexpected(sc.error());
        out.score = *sc;
    }
    if (const auto* elapsedVal = root.find("elapsedMs")) {
        const auto ms = asInt64(*elapsedVal, "elapsedMs");
        if (!ms) return std::unexpected(ms.error());
        out.elapsed = std::chrono::milliseconds{*ms};
    }
    if (const auto* pvVal = root.find("principalVariation")) {
        auto pv = decodeCoordArray(*pvVal, "principalVariation");
        if (!pv) return std::unexpected(pv.error());
        out.principalVariation = std::move(*pv);
    }
    if (const auto* candsVal = root.find("candidates")) {
        const auto* arr = candsVal->asArray();
        if (!arr) return fail(JsonErrorCode::TypeMismatch, "candidates must be an array");
        out.candidates.reserve(arr->size());
        for (const JsonValue& item : *arr) {
            auto cand = decodeCandidate(item);
            if (!cand) return std::unexpected(cand.error());
            out.candidates.push_back(std::move(*cand));
        }
    }
    if (const auto* sideVal = root.find("sideToMove")) {
        const auto side = parseSide(*sideVal, "sideToMove");
        if (!side) return std::unexpected(side.error());
        out.sideToMove = *side;
    }
    if (const auto* pvCountVal = root.find("pvCount")) {
        const auto pvCount = asInt32(*pvCountVal, "pvCount");
        if (!pvCount) return std::unexpected(pvCount.error());
        out.pvCount = *pvCount;
    }
    return out;
}

std::expected<BoardLayout, JsonError> decodeBoardLayout(const JsonValue& v) {
    if (!v.isObject()) return fail(JsonErrorCode::TypeMismatch, "layout must be an object");
    BoardLayout layout;
    if (const auto* torusVal = v.find("torus")) {
        const auto torus = torusVal->asBool();
        if (!torus) return fail(JsonErrorCode::TypeMismatch, "layout.torus must be a boolean");
        layout.torus = *torus;
    }
    if (const auto* blockedVal = v.find("blocked")) {
        auto blocked = decodeCoordArray(*blockedVal, "layout.blocked");
        if (!blocked) return std::unexpected(blocked.error());
        layout.blocked = std::move(*blocked);
    }
    if (const auto* portalsVal = v.find("portals")) {
        const auto* arr = portalsVal->asArray();
        if (!arr) return fail(JsonErrorCode::TypeMismatch, "layout.portals must be an array");
        layout.portals.reserve(arr->size());
        for (const JsonValue& pairVal : *arr) {
            const auto* pairArr = pairVal.asArray();
            if (!pairArr || pairArr->size() != 2) {
                return fail(JsonErrorCode::TypeMismatch,
                            "each portal must be an array of two coords");
            }
            const auto a = decodeCoord((*pairArr)[0], "portal[0]");
            if (!a) return std::unexpected(a.error());
            const auto b = decodeCoord((*pairArr)[1], "portal[1]");
            if (!b) return std::unexpected(b.error());
            layout.portals.emplace_back(*a, *b);
        }
    }
    if (const auto* extVal = v.find("extensions")) {
        auto ext = decodeValueMap(*extVal, "layout.extensions");
        if (!ext) return std::unexpected(ext.error());
        layout.extensions = std::move(*ext);
    }
    return layout;
}

std::expected<ResultCode, JsonError> parseResultCode(std::string_view text) {
    if (text == "ok") return ResultCode::Ok;
    if (text == "unsupported") return ResultCode::Unsupported;
    if (text == "busy") return ResultCode::Busy;
    if (text == "notReady") return ResultCode::NotReady;
    if (text == "transportFailed") return ResultCode::TransportFailed;
    if (text == "invalidJson") return ResultCode::InvalidJson;
    if (text == "invalidHandle") return ResultCode::InvalidHandle;
    if (text == "invalidProfile") return ResultCode::InvalidProfile;
    if (text == "invalidValue") return ResultCode::InvalidValue;
    return fail(JsonErrorCode::InvalidValue, "unknown result code");
}

}  // namespace

std::string toJson(const SearchEvent& event, WinratePerspective winratePerspective) {
    Writer w{128};
    w.beginObject();
    w.field("schemaVersion", static_cast<std::int64_t>(kSchemaVersion));

    if (const auto* info = std::get_if<InfoEvent>(&event)) {
        w.field("type", std::string_view{"info"});
        if (info->depth) w.field("depth", static_cast<std::int64_t>(*info->depth));
        if (info->nodes) w.field("nodes", *info->nodes);
        if (info->score) {
            w.key("score");
            writeScore(w, *info->score);
        }
        if (info->elapsed) w.field("elapsedMs", info->elapsed->count());
        if (!info->principalVariation.empty()) {
            w.key("principalVariation");
            writeCoordArray(w, info->principalVariation);
        }
        if (!info->candidates.empty()) {
            w.key("candidates");
            w.beginArray();
            for (const Candidate& cand : info->candidates) {
                writeCandidate(w, cand, info->sideToMove, winratePerspective);
            }
            w.endArray();
        }
        if (info->sideToMove) w.field("sideToMove", sideName(*info->sideToMove));
        if (info->pvCount) w.field("pvCount", static_cast<std::int64_t>(*info->pvCount));
        if (info->score && info->sideToMove) {
            w.key("blackView");
            w.beginObject();
            w.key("score");
            writeScore(w, blackView(*info->score, *info->sideToMove));
            w.endObject();
        }
    } else if (const auto* best = std::get_if<BestMoveEvent>(&event)) {
        w.field("type", std::string_view{"bestMove"});
        w.key("coord");
        writeCoord(w, best->coord);
    } else if (std::holds_alternative<SwapEvent>(event)) {
        w.field("type", std::string_view{"swap"});
    } else if (std::holds_alternative<PassEvent>(event)) {
        w.field("type", std::string_view{"pass"});
    } else if (std::holds_alternative<ResignEvent>(event)) {
        w.field("type", std::string_view{"resign"});
    } else if (const auto* err = std::get_if<ErrorEvent>(&event)) {
        w.field("type", std::string_view{"error"});
        w.field("message", std::string_view{err->message});
    } else if (const auto* msg = std::get_if<MessageEvent>(&event)) {
        w.field("type", std::string_view{"message"});
        w.field("text", std::string_view{msg->text});
    } else if (const auto* unparsed = std::get_if<UnparsedEvent>(&event)) {
        w.field("type", std::string_view{"unparsed"});
        w.field("line", std::string_view{unparsed->line});
        if (!unparsed->tokens.empty()) {
            w.key("tokens");
            w.beginArray();
            for (const lex::GuessedToken& gt : unparsed->tokens) writeGuessedToken(w, gt);
            w.endArray();
        }
    } else if (const auto* custom = std::get_if<CustomEvent>(&event)) {
        w.field("type", std::string_view{"custom"});
        w.field("tag", std::string_view{custom->tag});
        w.key("fields");
        w.beginArray();
        for (const auto& [k, val] : custom->fields) {
            w.beginObject();
            w.field("key", std::string_view{k});
            writeTaggedValueBody(w, val);
            w.endObject();
        }
        w.endArray();
    }

    w.endObject();
    return std::move(w).take();
}

std::string toJson(const Rules& rules) {
    Writer w{96};
    w.beginObject();
    w.field("schemaVersion", static_cast<std::int64_t>(kSchemaVersion));
    w.field("board", boardRuleName(rules.board));
    w.field("opening", openingRuleName(rules.opening));
    if (rules.maxMoves) w.field("maxMoves", static_cast<std::int64_t>(*rules.maxMoves));
    if (!rules.extensions.empty()) {
        w.key("extensions");
        writeValueMap(w, rules.extensions);
    }
    w.endObject();
    return std::move(w).take();
}

std::string toJson(const Position& position) {
    Writer w{128};
    w.beginObject();
    w.field("schemaVersion", static_cast<std::int64_t>(kSchemaVersion));
    w.field("width", static_cast<std::int64_t>(position.width()));
    w.field("height", static_cast<std::int64_t>(position.height()));
    const BoardLayout& layout = position.layout();
    if (layout != BoardLayout{}) {
        w.key("layout");
        w.beginObject();
        if (layout.torus) w.field("torus", true);
        if (!layout.blocked.empty()) {
            w.key("blocked");
            writeCoordArray(w, layout.blocked);
        }
        if (!layout.portals.empty()) {
            w.key("portals");
            w.beginArray();
            for (const auto& [a, b] : layout.portals) {
                w.beginArray();
                writeCoord(w, a);
                writeCoord(w, b);
                w.endArray();
            }
            w.endArray();
        }
        if (!layout.extensions.empty()) {
            w.key("extensions");
            writeValueMap(w, layout.extensions);
        }
        w.endObject();
    }
    w.key("moves");
    w.beginArray();
    for (const Move m : position.moves()) writeMove(w, m);
    w.endArray();
    w.endObject();
    return std::move(w).take();
}

std::string toJson(const Limits& limits) {
    Writer w{96};
    w.beginObject();
    w.field("schemaVersion", static_cast<std::int64_t>(kSchemaVersion));
    if (limits.turnTime) w.field("turnTimeMs", limits.turnTime->count());
    if (limits.matchTime) w.field("matchTimeMs", limits.matchTime->count());
    if (limits.maxDepth) w.field("maxDepth", static_cast<std::int64_t>(*limits.maxDepth));
    if (limits.maxNodes) w.field("maxNodes", *limits.maxNodes);
    w.endObject();
    return std::move(w).take();
}

std::string toJson(const Capabilities& capabilities) {
    Writer w{160};
    w.beginObject();
    w.field("schemaVersion", static_cast<std::int64_t>(kSchemaVersion));
    w.field("canStop", capabilities.canStop);
    w.field("blocksHost", capabilities.blocksHost);
    w.field("enforceableDeadline", capabilities.enforceableDeadline);
    w.field("rectangularBoards", capabilities.rectangularBoards);
    w.field("maxMultiPv", static_cast<std::int64_t>(capabilities.maxMultiPv));
    w.field("analysisCommand", capabilities.analysisCommand);
    w.endObject();
    return std::move(w).take();
}

std::string toJson(const EngineInfo& info) {
    Writer w{96};
    w.beginObject();
    w.field("schemaVersion", static_cast<std::int64_t>(kSchemaVersion));
    w.field("name", std::string_view{info.name});
    w.field("version", std::string_view{info.version});
    w.field("author", std::string_view{info.author});
    w.endObject();
    return std::move(w).take();
}

std::string toJson(const ApiResult& result) {
    Writer w{96};
    w.beginObject();
    w.field("schemaVersion", static_cast<std::int64_t>(kSchemaVersion));
    w.field("ok", result.ok);
    w.field("code", toString(result.code));
    if (!result.message.empty()) w.field("message", std::string_view{result.message});
    w.endObject();
    return std::move(w).take();
}

std::string toJsonOptions(const std::map<std::string, Value>& options) {
    Writer w{128};
    w.beginObject();
    w.field("schemaVersion", static_cast<std::int64_t>(kSchemaVersion));
    w.key("options");
    writeValueMap(w, options);
    w.endObject();
    return std::move(w).take();
}

std::expected<SearchEvent, JsonError> readSearchEvent(std::string_view text) {
    const auto parsed = parse(text);
    if (!parsed) return std::unexpected(parsed.error());
    if (const auto ok = checkSchemaVersion(*parsed); !ok) return std::unexpected(ok.error());

    const auto* typeVal = parsed->find("type");
    if (!typeVal) return fail(JsonErrorCode::MissingField, "event requires type");
    const auto typeStr = typeVal->asString();
    if (!typeStr) return fail(JsonErrorCode::TypeMismatch, "event.type must be a string");

    if (*typeStr == "info") {
        auto info = decodeInfoEvent(*parsed);
        if (!info) return std::unexpected(info.error());
        return SearchEvent{std::move(*info)};
    }
    if (*typeStr == "bestMove") {
        const auto* coordVal = parsed->find("coord");
        if (!coordVal) return fail(JsonErrorCode::MissingField, "bestMove requires coord");
        const auto coord = decodeCoord(*coordVal, "coord");
        if (!coord) return std::unexpected(coord.error());
        return SearchEvent{BestMoveEvent{*coord}};
    }
    if (*typeStr == "swap") return SearchEvent{SwapEvent{}};
    if (*typeStr == "pass") return SearchEvent{PassEvent{}};
    if (*typeStr == "resign") return SearchEvent{ResignEvent{}};
    if (*typeStr == "error") {
        const auto* msgVal = parsed->find("message");
        if (!msgVal) return fail(JsonErrorCode::MissingField, "error event requires message");
        const auto msg = msgVal->asString();
        if (!msg) return fail(JsonErrorCode::TypeMismatch, "error.message must be a string");
        return SearchEvent{ErrorEvent{std::string{*msg}}};
    }
    if (*typeStr == "message") {
        const auto* textVal = parsed->find("text");
        if (!textVal) return fail(JsonErrorCode::MissingField, "message event requires text");
        const auto msg = textVal->asString();
        if (!msg) return fail(JsonErrorCode::TypeMismatch, "message.text must be a string");
        return SearchEvent{MessageEvent{std::string{*msg}}};
    }
    if (*typeStr == "unparsed") {
        const auto* lineVal = parsed->find("line");
        if (!lineVal) return fail(JsonErrorCode::MissingField, "unparsed event requires line");
        const auto line = lineVal->asString();
        if (!line) return fail(JsonErrorCode::TypeMismatch, "unparsed.line must be a string");
        UnparsedEvent ev{std::string{*line}, {}};
        if (const auto* tokensVal = parsed->find("tokens")) {
            const auto* arr = tokensVal->asArray();
            if (!arr) return fail(JsonErrorCode::TypeMismatch, "unparsed.tokens must be an array");
            ev.tokens.reserve(arr->size());
            for (const JsonValue& item : *arr) {
                auto tok = decodeGuessedToken(item);
                if (!tok) return std::unexpected(tok.error());
                ev.tokens.push_back(std::move(*tok));
            }
        }
        return SearchEvent{std::move(ev)};
    }
    if (*typeStr == "custom") {
        const auto* tagVal = parsed->find("tag");
        if (!tagVal) return fail(JsonErrorCode::MissingField, "custom event requires tag");
        const auto tag = tagVal->asString();
        if (!tag) return fail(JsonErrorCode::TypeMismatch, "custom.tag must be a string");
        CustomEvent ev{std::string{*tag}, {}};
        if (const auto* fieldsVal = parsed->find("fields")) {
            const auto* arr = fieldsVal->asArray();
            if (!arr) return fail(JsonErrorCode::TypeMismatch, "custom.fields must be an array");
            ev.fields.reserve(arr->size());
            for (const JsonValue& entry : *arr) {
                if (!entry.isObject()) {
                    return fail(JsonErrorCode::TypeMismatch, "custom field must be an object");
                }
                const auto* kVal = entry.find("key");
                if (!kVal) return fail(JsonErrorCode::MissingField, "custom field requires key");
                const auto kStr = kVal->asString();
                if (!kStr) return fail(JsonErrorCode::TypeMismatch, "custom field key not string");
                const auto* tVal = entry.find("type");
                const auto* vVal = entry.find("value");
                if (!vVal) return fail(JsonErrorCode::MissingField, "custom field requires value");
                std::expected<Value, JsonError> decoded =
                    tVal ? [&]() -> std::expected<Value, JsonError> {
                    const auto tStr = tVal->asString();
                    if (!tStr) {
                        return fail(JsonErrorCode::TypeMismatch,
                                    "custom field type must be a string");
                    }
                    return decodeTaggedValue(*tStr, *vVal);
                }()
                    : decodeValue(*vVal);
                if (!decoded) return std::unexpected(decoded.error());
                ev.fields.emplace_back(std::string{*kStr}, std::move(*decoded));
            }
        }
        return SearchEvent{std::move(ev)};
    }
    return fail(JsonErrorCode::InvalidValue, "unknown event type");
}

std::expected<Rules, JsonError> readRules(std::string_view text) {
    const auto parsed = parse(text);
    if (!parsed) return std::unexpected(parsed.error());
    if (const auto ok = checkSchemaVersion(*parsed); !ok) return std::unexpected(ok.error());

    Rules rules;
    if (const auto* boardVal = parsed->find("board")) {
        const auto s = boardVal->asString();
        if (!s) return fail(JsonErrorCode::TypeMismatch, "board must be a string");
        if (*s == "freestyle") {
            rules.board = BoardRule::Freestyle;
        } else if (*s == "standard") {
            rules.board = BoardRule::Standard;
        } else if (*s == "renju") {
            rules.board = BoardRule::Renju;
        } else {
            return fail(JsonErrorCode::InvalidValue, "unknown board rule");
        }
    }
    if (const auto* openingVal = parsed->find("opening")) {
        const auto s = openingVal->asString();
        if (!s) return fail(JsonErrorCode::TypeMismatch, "opening must be a string");
        if (*s == "free") {
            rules.opening = OpeningRule::FreeOpen;
        } else if (*s == "swap1") {
            rules.opening = OpeningRule::Swap1;
        } else if (*s == "swap2") {
            rules.opening = OpeningRule::Swap2;
        } else {
            return fail(JsonErrorCode::InvalidValue, "unknown opening rule");
        }
    }
    if (const auto* maxMovesVal = parsed->find("maxMoves")) {
        const auto m = asInt32(*maxMovesVal, "maxMoves");
        if (!m) return std::unexpected(m.error());
        rules.maxMoves = *m;
    }
    if (const auto* extVal = parsed->find("extensions")) {
        auto ext = decodeValueMap(*extVal, "extensions");
        if (!ext) return std::unexpected(ext.error());
        rules.extensions = std::move(*ext);
    }
    if (!validate(rules)) {
        return fail(JsonErrorCode::InvalidValue, "rules failed validation (maxMoves must be > 0)");
    }
    return rules;
}

std::expected<Position, JsonError> readPosition(std::string_view text) {
    const auto parsed = parse(text);
    if (!parsed) return std::unexpected(parsed.error());
    if (const auto ok = checkSchemaVersion(*parsed); !ok) return std::unexpected(ok.error());

    const auto* wVal = parsed->find("width");
    const auto* hVal = parsed->find("height");
    if (!wVal || !hVal) {
        return fail(JsonErrorCode::MissingField, "position requires width and height");
    }
    const auto width = asInt32(*wVal, "width");
    if (!width) return std::unexpected(width.error());
    const auto height = asInt32(*hVal, "height");
    if (!height) return std::unexpected(height.error());

    BoardLayout layout;
    if (const auto* layoutVal = parsed->find("layout")) {
        auto decoded = decodeBoardLayout(*layoutVal);
        if (!decoded) return std::unexpected(decoded.error());
        layout = std::move(*decoded);
    }

    auto pos = Position::create(*width, *height, std::move(layout));
    if (!pos) {
        return fail(JsonErrorCode::InvalidValue, pos.error() == PositionError::InvalidBoardSize
                                                     ? "invalid board dimensions"
                                                     : "layout cell outside board");
    }

    if (const auto* movesVal = parsed->find("moves")) {
        const auto* arr = movesVal->asArray();
        if (!arr) return fail(JsonErrorCode::TypeMismatch, "moves must be an array");
        for (const JsonValue& item : *arr) {
            const auto coord = decodeCoord(item, "move");
            if (!coord) return std::unexpected(coord.error());
            if (const auto* sideVal = item.find("side")) {
                const auto side = parseSide(*sideVal, "move.side");
                if (!side) return std::unexpected(side.error());
                if (*side != pos->sideToMove()) {
                    return fail(JsonErrorCode::InvalidValue,
                                "move.side does not match alternating turn order");
                }
            }
            if (const auto played = pos->play(*coord); !played) {
                switch (played.error()) {
                case PositionError::OutOfBounds:
                    return fail(JsonErrorCode::InvalidValue, "move outside board");
                case PositionError::Blocked:
                    return fail(JsonErrorCode::InvalidValue, "move on blocked cell");
                case PositionError::Occupied:
                    return fail(JsonErrorCode::InvalidValue, "move on occupied cell");
                case PositionError::InvalidBoardSize:
                    return fail(JsonErrorCode::InvalidValue, "invalid board size");
                }
            }
        }
    }
    return std::move(*pos);
}

namespace {
std::expected<Limits, JsonError> decodeLimits(const JsonValue& root) {
    if (const auto ok = checkSchemaVersion(root); !ok) return std::unexpected(ok.error());
    Limits limits;
    if (const auto* turnVal = root.find("turnTimeMs")) {
        const auto ms = asInt64(*turnVal, "turnTimeMs");
        if (!ms) return std::unexpected(ms.error());
        limits.turnTime = std::chrono::milliseconds{*ms};
    }
    if (const auto* matchVal = root.find("matchTimeMs")) {
        const auto ms = asInt64(*matchVal, "matchTimeMs");
        if (!ms) return std::unexpected(ms.error());
        limits.matchTime = std::chrono::milliseconds{*ms};
    }
    if (const auto* depthVal = root.find("maxDepth")) {
        const auto depth = asInt32(*depthVal, "maxDepth");
        if (!depth) return std::unexpected(depth.error());
        limits.maxDepth = *depth;
    }
    if (const auto* nodesVal = root.find("maxNodes")) {
        const auto nodes = asInt64(*nodesVal, "maxNodes");
        if (!nodes) return std::unexpected(nodes.error());
        limits.maxNodes = *nodes;
    }
    return limits;
}
}  // namespace

std::expected<Limits, JsonError> readLimits(std::string_view text) {
    return parse(text).and_then(decodeLimits);
}

std::expected<SearchLimits, ApiResult> readSearchLimits(std::string_view text) {
    const auto parsed = parse(text);
    if (!parsed)
        return std::unexpected(ApiResult{false, ResultCode::InvalidJson, parsed.error().message});
    const auto limits = decodeLimits(*parsed);
    if (!limits)
        return std::unexpected(ApiResult{false, ResultCode::InvalidJson, limits.error().message});

    SearchLimits search{*limits};
    if (const auto* value = parsed->find("multiPv")) {
        const auto count = asInt32(*value, "multiPv");
        if (!count || *count < 1) {
            return std::unexpected(ApiResult{false, ResultCode::InvalidValue,
                                             "multiPv must be a positive 32-bit integer"});
        }
        search.multiPv = *count;
    }
    if (const auto* value = parsed->find("minSecondMoveDistance")) {
        const auto distance = asInt32(*value, "minSecondMoveDistance");
        if (!distance || *distance < 0) {
            return std::unexpected(
                ApiResult{false, ResultCode::InvalidValue,
                          "minSecondMoveDistance must be a non-negative 32-bit integer"});
        }
        search.minSecondMoveDistance = *distance;
    }
    return search;
}

std::expected<Capabilities, JsonError> readCapabilities(std::string_view text) {
    const auto parsed = parse(text);
    if (!parsed) return std::unexpected(parsed.error());
    if (const auto ok = checkSchemaVersion(*parsed); !ok) return std::unexpected(ok.error());

    Capabilities caps;
    const auto   readBool = [&](std::string_view key,
                              bool&            target) -> std::expected<void, JsonError> {
        if (const auto* v = parsed->find(key)) {
            const auto b = v->asBool();
            if (!b) return fail(JsonErrorCode::TypeMismatch, std::string{key} + " must be bool");
            target = *b;
        }
        return {};
    };
    if (const auto r = readBool("canStop", caps.canStop); !r) return std::unexpected(r.error());
    if (const auto r = readBool("blocksHost", caps.blocksHost); !r) {
        return std::unexpected(r.error());
    }
    if (const auto r = readBool("enforceableDeadline", caps.enforceableDeadline); !r) {
        return std::unexpected(r.error());
    }
    if (const auto r = readBool("rectangularBoards", caps.rectangularBoards); !r) {
        return std::unexpected(r.error());
    }
    if (const auto* maxPvVal = parsed->find("maxMultiPv")) {
        const auto maxPv = asInt32(*maxPvVal, "maxMultiPv");
        if (!maxPv) return std::unexpected(maxPv.error());
        if (*maxPv < 0) return fail(JsonErrorCode::InvalidValue, "maxMultiPv must be >= 0");
        caps.maxMultiPv = *maxPv;
    }
    if (const auto r = readBool("analysisCommand", caps.analysisCommand); !r) {
        return std::unexpected(r.error());
    }
    return caps;
}

std::expected<EngineInfo, JsonError> readEngineInfo(std::string_view text) {
    const auto parsed = parse(text);
    if (!parsed) return std::unexpected(parsed.error());
    if (const auto ok = checkSchemaVersion(*parsed); !ok) return std::unexpected(ok.error());

    EngineInfo info;
    const auto readStr = [&](std::string_view key,
                             std::string&     target) -> std::expected<void, JsonError> {
        if (const auto* v = parsed->find(key)) {
            const auto s = v->asString();
            if (!s) return fail(JsonErrorCode::TypeMismatch, std::string{key} + " must be string");
            target = std::string{*s};
        }
        return {};
    };
    if (const auto r = readStr("name", info.name); !r) return std::unexpected(r.error());
    if (const auto r = readStr("version", info.version); !r) return std::unexpected(r.error());
    if (const auto r = readStr("author", info.author); !r) return std::unexpected(r.error());
    return info;
}

std::expected<ApiResult, JsonError> readApiResult(std::string_view text) {
    const auto parsed = parse(text);
    if (!parsed) return std::unexpected(parsed.error());
    if (const auto ok = checkSchemaVersion(*parsed); !ok) return std::unexpected(ok.error());

    const auto* okVal = parsed->find("ok");
    if (!okVal) return fail(JsonErrorCode::MissingField, "result requires ok");
    const auto okBool = okVal->asBool();
    if (!okBool) return fail(JsonErrorCode::TypeMismatch, "result.ok must be a boolean");

    ApiResult result{*okBool, *okBool ? ResultCode::Ok : ResultCode::InvalidJson, {}};
    if (const auto* codeVal = parsed->find("code")) {
        const auto codeStr = codeVal->asString();
        if (!codeStr) return fail(JsonErrorCode::TypeMismatch, "result.code must be a string");
        const auto code = parseResultCode(*codeStr);
        if (!code) return std::unexpected(code.error());
        result.code = *code;
    } else if (!*okBool) {
        return fail(JsonErrorCode::MissingField, "error result requires code");
    }
    if (const auto* msgVal = parsed->find("message")) {
        const auto msg = msgVal->asString();
        if (!msg) return fail(JsonErrorCode::TypeMismatch, "result.message must be a string");
        result.message = std::string{*msg};
    }
    return result;
}

std::expected<std::map<std::string, Value>, JsonError> readOptions(std::string_view text) {
    const auto parsed = parse(text);
    if (!parsed) return std::unexpected(parsed.error());
    if (const auto ok = checkSchemaVersion(*parsed); !ok) return std::unexpected(ok.error());

    const auto* optsVal = parsed->find("options");
    if (!optsVal) return fail(JsonErrorCode::MissingField, "options document requires options");
    return decodeValueMap(*optsVal, "options");
}

}  // namespace gomo::json
