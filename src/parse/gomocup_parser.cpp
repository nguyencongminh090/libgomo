// The parse layer's built-in Gomocup shape set.
#include "gomo/parse/gomocup_parser.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "gomo/core/line_shape.hpp"
#include "gomo/core/record.hpp"
#include "gomo/core/token.hpp"

namespace gomo::parse {
namespace {

using grammar::PairForm;
using grammar::RecordSpec;
using grammar::ShapeBuilder;
using grammar::ShapeMatch;
using grammar::ShapeSet;
using grammar::Tier;
using lex::TokenKind;

// Rapfi PVs use both zero-based coordinates and labels with no skipped column.
std::optional<Coord> point(std::string_view text) {
    if (auto coord = lex::parseCoord(text)) return coord;
    return lex::parseLabel(text);
}

// UCI-like and Bestline PVs keep the valid prefix of an interrupted path.
std::vector<Coord> path(std::string_view text) {
    std::vector<Coord> pv;
    for (const auto& word : lex::splitLexemes(text)) {
        auto coord = point(word.text);
        if (!coord) break;
        pv.push_back(*coord);
    }
    return pv;
}

// Rapfi's normal MultiPV ranks are one-based.
std::optional<int> rankTag(std::string_view word) {
    if (word.size() < 3 || word.front() != '(' || word.back() != ')') return std::nullopt;
    auto rank = lex::parseNatural(word.substr(1, word.size() - 2));
    return rank && *rank >= 1 ? rank : std::nullopt;
}

// MCTS appends candidate rates in parentheses after the rank tag.
bool readParenRates(std::string_view field, std::size_t from, Candidate& cand) {
    const auto open = field.find('(', from);
    if (open == std::string_view::npos) return false;
    const auto close = field.find(')', open + 1);
    if (close == std::string_view::npos) return false;

    const auto tok = lex::splitLexemes(field.substr(open + 1, close - open - 1), ",");
    bool       any = false;
    for (std::size_t i = 0; i + 1 < tok.size(); i += 2) {
        if (tok[i].text == "W") {
            if (auto w = lex::parsePercentRate(tok[i + 1].text)) {
                cand.winrate = w;
                any          = true;
            }
        } else if (tok[i].text == "D") {
            if (auto d = lex::parsePercentRate(tok[i + 1].text)) {
                cand.drawrate = d;
                any           = true;
            }
        }
    }
    return any;
}

// The original line preserves spacing after MESSAGE that a Text slot drops.
std::string messageText(std::string_view line) {
    return std::string{lex::restOfLine(line, line.find_first_not_of(" \t\r\n")).substr(8)};
}

// Preserve field order so a malformed duplicate cannot wipe a value or repair an invalid rank.
SearchEvent mapUciInfo(const ShapeMatch& match) {
    const auto& fields = match.record("info")->fields;
    if (fields.empty() || (fields.front().key != "depth" && fields.front().key != "multipv")) {
        return MessageEvent{messageText(match.line)};
    }

    InfoEvent                   info;
    std::optional<int>          rank;
    std::optional<Score>        score;
    std::optional<std::int64_t> visits;
    std::optional<double>       winrate;
    std::optional<double>       drawrate;
    std::vector<Coord>          pv;

    for (const auto& field : fields) {
        const auto key = field.key;
        if (key == "depth") {
            // Depth still counts when the selective depth after the dash is malformed.
            const auto val = field.text;
            if (auto d = lex::parseNatural(val.substr(0, val.find('-')))) info.depth = d;
        } else if (key == "multipv") {
            if (!field.value) return MessageEvent{messageText(match.line)};
            const auto r = std::get<std::int64_t>(field.value->value);
            if (r < 1) return MessageEvent{messageText(match.line)};
            rank = static_cast<int>(r);
        } else if (key == "pv") {
            pv = path(field.text);
        } else if (!field.value) {
            continue;
        } else if (key == "ev") {
            score = std::get<Score>(field.value->value);
        } else if (key == "n") {
            info.nodes = std::get<std::int64_t>(field.value->value);
        } else if (key == "v") {
            visits = std::get<std::int64_t>(field.value->value);
        } else if (key == "w") {
            winrate = std::get<double>(field.value->value);
        } else if (key == "d") {
            drawrate = std::get<double>(field.value->value);
        } else if (key == "tm") {
            info.elapsed = std::chrono::milliseconds{std::get<std::int64_t>(field.value->value)};
        }
    }

    const bool hasSummary = info.depth || info.nodes || info.elapsed || score || !pv.empty();
    if (rank) {
        if (!hasSummary && !visits && !winrate && !drawrate) {
            return MessageEvent{messageText(match.line)};
        }
        Candidate cand;
        cand.rank = rank;
        if (!pv.empty()) cand.move = pv.front();
        cand.score              = score;
        cand.visits             = visits;
        cand.winrate            = winrate;
        cand.drawrate           = drawrate;
        cand.principalVariation = std::move(pv);
        if (*rank == 1) {
            info.score              = cand.score;
            info.principalVariation = cand.principalVariation;
        }
        info.candidates.push_back(std::move(cand));
        return info;
    }
    if (!hasSummary) return MessageEvent{messageText(match.line)};
    info.score              = score;
    info.principalVariation = std::move(pv);
    return info;
}

// An empty Bestline path leaves the engine's message intact.
SearchEvent mapBestline(const ShapeMatch& match) {
    InfoEvent info;
    info.principalVariation = path(*match.get<std::string>("pv"));
    if (info.principalVariation.empty()) return MessageEvent{messageText(match.line)};
    return info;
}

// Rapfi's normal output uses field positions for ranked lines.
SearchEvent mapNormalInfo(const ShapeMatch& match) {
    const auto& text = *match.get<std::string>("text");
    // Keep empty fields and read single-word values, which a delimited Record cannot do.
    const auto fields = lex::splitFields(text, "|");
    const auto first  = lex::splitLexemes(fields[0].text);
    if (first.empty()) return MessageEvent{messageText(match.line)};
    const auto rank = rankTag(first[0].text);
    if (!rank && first[0].text != "Speed" && first[0].text != "Depth") {
        return MessageEvent{messageText(match.line)};
    }

    InfoEvent info;
    bool      any = false;
    Candidate cand;
    if (rank) cand.rank = rank;

    for (std::size_t f = 0; f < fields.size(); ++f) {
        auto tok = lex::splitLexemes(fields[f].text);
        if (tok.empty()) continue;
        const auto key = tok[0].text;
        if (rank && f == 0) {
            if (tok.size() >= 2) {
                if (auto sc = lex::parseScore(tok[1].text)) {
                    cand.score = sc;
                    any        = true;
                }
            }
            if (readParenRates(fields[0].text, key.size(), cand)) any = true;
        } else if (rank && f == 1 && tok.size() == 1 && key.find(',') == std::string_view::npos &&
                   key.front() >= '0' && key.front() <= '9') {
            if (auto d = lex::parseNatural(key.substr(0, key.find('-')))) {
                info.depth = d;
                any        = true;
            }
        } else if (key == "Depth" && tok.size() >= 2) {
            const auto val = tok[1].text;
            if (auto d = lex::parseNatural(val.substr(0, val.find('-')))) {
                info.depth = d;
                any        = true;
            }
        } else if (key == "Eval" && tok.size() >= 2) {
            if (auto sc = lex::parseScore(tok[1].text)) {
                if (rank) cand.score = sc;
                else info.score = sc;
                any = true;
            }
        } else if ((key == "Node" || key == "Visit") && tok.size() >= 2) {
            if (auto n = lex::parseCount(tok[1].text)) {
                info.nodes = n;
                any        = true;
            }
        } else if (rank && key == "V" && tok.size() >= 2) {
            if (auto v = lex::parseCount(tok[1].text)) {
                cand.visits = v;
                any         = true;
            }
        } else if (key == "Time" && tok.size() >= 2) {
            if (auto t = lex::parseDuration(tok[1].text)) {
                info.elapsed = t;
                any          = true;
            }
        } else if (auto pv = path(fields[f].text); !pv.empty() && pv.size() == tok.size()) {
            if (rank) {
                cand.move               = pv.front();
                cand.principalVariation = std::move(pv);
            } else {
                info.principalVariation = std::move(pv);
            }
            any = true;
        }
    }
    if (!any) return MessageEvent{messageText(match.line)};
    if (rank) {
        if (*rank == 1) {
            info.score              = cand.score;
            info.principalVariation = cand.principalVariation;
        }
        info.candidates.push_back(std::move(cand));
    }
    return info;
}

// Reader threads share the same immutable shapes.
const ShapeSet& builtinShapes() {
    static const ShapeSet shapes = [] {
        ShapeSet set;
        // A rejected constant shape is a programming error covered by the equivalence tests.
        const auto addShape = [&set](Tier tier, grammar::LineShape shape) {
            (void)set.add(tier, std::move(shape));
        };
        const RecordSpec uciSpec{
            .pairs       = PairForm::Blank,
            .delimiter   = "",
            .keys        = {{"depth", TokenKind::Range},
                            {"multipv", TokenKind::Natural},
                            {"ev", TokenKind::Score},
                            {"n", TokenKind::Count},
                            {"v", TokenKind::Count},
                            {"w", TokenKind::PercentRate},
                            {"d", TokenKind::PercentRate},
                            {"tm", TokenKind::Natural},
                            {"pv", TokenKind::Text}},
            .keepUnknown = false,
            .leadingKey  = true,
        };

        addShape(Tier::Terminal, ShapeBuilder{"swap"}.keyword("SWAP").emit(SwapEvent{}));
        addShape(Tier::Terminal, ShapeBuilder{"error"}
                                     .prefix("ERROR ")
                                     .slot("message", TokenKind::Text)
                                     .map([](const ShapeMatch& match) {
                                         return ErrorEvent{*match.get<std::string>("message")};
                                     }));
        addShape(Tier::Terminal, ShapeBuilder{"error-bare"}.keyword("ERROR").emit(ErrorEvent{""}));
        addShape(
            Tier::Terminal,
            ShapeBuilder{"move"}.slot("coord", TokenKind::Coord).map([](const ShapeMatch& match) {
                return BestMoveEvent{*match.get<Coord>("coord")};
            }));

        addShape(Tier::Builtin, ShapeBuilder{"message-ucilike"}
                                    .prefix("MESSAGE ")
                                    .record("info", uciSpec)
                                    .map(mapUciInfo));
        addShape(Tier::Builtin, ShapeBuilder{"message-bestline-pondering"}
                                    .prefix("MESSAGE [Pondering] Bestline ")
                                    .slot("pv", TokenKind::Text)
                                    .map(mapBestline));
        addShape(Tier::Builtin, ShapeBuilder{"message-bestline"}
                                    .prefix("MESSAGE Bestline ")
                                    .slot("pv", TokenKind::Text)
                                    .map(mapBestline));
        addShape(Tier::Builtin, ShapeBuilder{"message-normal-pondering"}
                                    .prefix("MESSAGE [Pondering] ")
                                    .slot("text", TokenKind::Text)
                                    .map(mapNormalInfo));
        addShape(Tier::Builtin, ShapeBuilder{"message"}
                                    .prefix("MESSAGE ")
                                    .slot("text", TokenKind::Text)
                                    .map(mapNormalInfo));
        return set;
    }();
    return shapes;
}

}  // namespace

SearchEvent parseGomocupLine(std::string_view line) { return builtinShapes().parse(line); }

std::optional<EngineInfo> parseGomocupAbout(std::string_view line) {
    static const RecordSpec aboutSpec{
        .pairs       = PairForm::Equals,
        .delimiter   = ",",
        .keys        = {{"name", TokenKind::Text},
                        {"version", TokenKind::Text},
                        {"author", TokenKind::Text}},
        .keepUnknown = false,
        .leadingKey  = false,
    };
    const auto record = grammar::readRecord(aboutSpec, line);
    if (!record) return std::nullopt;
    const auto* name = record->find("name");
    if (!name || name->text.empty()) return std::nullopt;
    EngineInfo info;
    info.name = std::string(name->text);
    if (const auto* version = record->find("version")) info.version = std::string(version->text);
    if (const auto* author = record->find("author")) info.author = std::string(author->text);
    return info;
}

}  // namespace gomo::parse
