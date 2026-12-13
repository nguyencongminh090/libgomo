#include "gomo/profile/request.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

#include "gomo/core/option_schema.hpp"
#include "gomo/core/token.hpp"
#include "gomo/profile/profile.hpp"

namespace gomo::profile {

namespace {

using Fail = std::unexpected<std::string>;

bool hasControl(std::string_view text) noexcept {
    return std::ranges::any_of(text, [](unsigned char c) { return c < 0x20 || c == 0x7f; });
}

// Validates that `tmpl` has no control characters, well-formed `{name}` placeholders, and only
// names listed in `allowed`.
std::expected<void, std::string> checkTemplate(std::string_view role, std::string_view tmpl,
                                               std::span<const std::string_view> allowed) {
    if (tmpl.empty()) return Fail(std::string(role) + " template is empty");
    if (hasControl(tmpl)) return Fail(std::string(role) + " template holds a control character");
    for (std::size_t i = 0; i < tmpl.size(); ++i) {
        if (tmpl[i] == '}') return Fail("unmatched '}' in " + std::string(role) + " template");
        if (tmpl[i] != '{') continue;
        const auto close = tmpl.find('}', i + 1);
        if (close == std::string_view::npos) {
            return Fail("unclosed '{' in " + std::string(role) + " template");
        }
        const std::string_view name = tmpl.substr(i + 1, close - i - 1);
        if (name.empty() || name.find('{') != std::string_view::npos) {
            return Fail("bad placeholder in " + std::string(role) + " template");
        }
        if (!std::ranges::contains(allowed, name)) {
            return Fail("unknown placeholder '{" + std::string(name) + "}' in " +
                        std::string(role) + " template");
        }
        i = close;
    }
    return {};
}

bool usesPlaceholder(std::string_view tmpl, std::string_view placeholder) noexcept {
    return tmpl.find(placeholder) != std::string_view::npos;
}

template <typename Lookup> std::string expandTemplate(std::string_view tmpl, Lookup&& lookup) {
    std::string out;
    out.reserve(tmpl.size() + 16);
    for (std::size_t i = 0; i < tmpl.size(); ++i) {
        if (tmpl[i] != '{') {
            out.push_back(tmpl[i]);
            continue;
        }
        const auto close = tmpl.find('}', i + 1);
        if (close == std::string_view::npos) {
            out.push_back(tmpl[i]);
            continue;
        }
        out += lookup(tmpl.substr(i + 1, close - i - 1));
        i = close;
    }
    return out;
}

std::span<const std::string_view> loopPlaceholders(RequestLoop loop) noexcept {
    static constexpr std::array<std::string_view, 5> kCoord{"coord", "x", "y", "width", "height"};
    static constexpr std::array<std::string_view, 8> kPortal{"a",  "b",  "ax",    "ay",
                                                             "bx", "by", "width", "height"};
    switch (loop) {
    case RequestLoop::Wall:
    case RequestLoop::RootExclusion: return kCoord;
    case RequestLoop::Portal: return kPortal;
    }
    return kCoord;
}

std::optional<RequestCondition> secondMove(const SearchRequest& request) noexcept {
    const auto& pos = request.position;
    if (request.minSecondMoveDistance <= 0) return std::nullopt;
    if (pos.moves().size() == 2 && pos.sideToMove() == Side::Black) {
        return RequestCondition::SecondMoveBlack;
    }
    if (pos.moves().size() == 1 && pos.sideToMove() == Side::White) {
        return RequestCondition::SecondMoveWhite;
    }
    return std::nullopt;
}

bool evaluateCondition(RequestCondition condition, const SearchRequest& request) noexcept {
    const Position&    pos    = request.position;
    const BoardLayout& layout = pos.layout();
    switch (condition) {
    case RequestCondition::Always: return true;
    case RequestCondition::Square: return pos.width() == pos.height();
    case RequestCondition::Rect: return pos.width() != pos.height();
    case RequestCondition::MaxMoves: return request.rules.maxMoves.has_value();
    case RequestCondition::Torus: return layout.torus;
    case RequestCondition::EmptyBoard: return pos.moves().empty() && layout.blocked.empty();
    case RequestCondition::HasBoardEntries: return !pos.moves().empty() || !layout.blocked.empty();
    case RequestCondition::NoMoves: return pos.moves().empty();
    case RequestCondition::HasMoves: return !pos.moves().empty();
    case RequestCondition::HasWalls: return !layout.blocked.empty();
    case RequestCondition::HasPortals: return !layout.portals.empty();
    case RequestCondition::HasRootExclusions: return !request.rootExclusions.empty();
    case RequestCondition::NoRootExclusions: return request.rootExclusions.empty();
    case RequestCondition::MultiPv: return request.multiPv > 1 && !secondMove(request);
    case RequestCondition::SecondMoveBlack:
    case RequestCondition::SecondMoveWhite: return secondMove(request) == condition;
    case RequestCondition::ExplicitSearch: return request.multiPv > 1 || secondMove(request);
    }
    return false;
}

bool stepUsesRule(const RequestStep& step) noexcept {
    const auto* line = std::get_if<LineStep>(&step);
    return line && usesPlaceholder(line->line, "{rule}");
}

bool sameRuleKey(const RuleMapping& a, const RuleMapping& b) noexcept {
    return a.board == b.board && a.opening == b.opening && a.extensions == b.extensions;
}

bool hasAnyLimit(const Limits& limits) noexcept {
    return limits.turnTime.has_value() || limits.matchTime.has_value() ||
           limits.maxDepth.has_value() || limits.maxNodes.has_value();
}

EncodedRequest encodeLimitLines(const Limits& limits, const OptionTable& options) {
    struct Entry {
        LimitField                  field;
        std::optional<std::int64_t> value;
    };
    using enum LimitField;
    const auto  ms        = [](std::chrono::milliseconds t) { return t.count(); };
    const Entry entries[] = {
        {TurnTime, limits.turnTime.transform(ms)},
        {MatchTime, limits.matchTime.transform(ms)},
        {MaxDepth, limits.maxDepth},
        {MaxNodes, limits.maxNodes},
    };
    std::vector<std::string> lines;
    for (const auto& [field, value] : entries) {
        if (!value) continue;
        const auto mapped = options.limitOptions.find(field);
        if (mapped == options.limitOptions.end()) return std::unexpected(EngineError::Unsupported);
        const OptionDef* option = options.find(mapped->second);
        if (!option || option->schema.name == kPvCountOption) {
            return std::unexpected(EngineError::Unsupported);
        }
        auto line = optionLine(*option, *value);
        if (!line) return std::unexpected(EngineError::Unsupported);
        lines.push_back(std::move(*line));
    }
    return lines;
}

std::string formatCoordItem(std::string_view tmpl, Coord c, int width, int height) {
    return expandTemplate(tmpl, [&](std::string_view key) -> std::string {
        if (key == "coord") return lex::formatCoord(c);
        if (key == "x") return lex::formatInt(c.x);
        if (key == "y") return lex::formatInt(c.y);
        if (key == "width") return lex::formatInt(width);
        if (key == "height") return lex::formatInt(height);
        return {};
    });
}

std::string formatPortalItem(std::string_view tmpl, Coord a, Coord b, int width, int height) {
    return expandTemplate(tmpl, [&](std::string_view key) -> std::string {
        if (key == "a") return lex::formatCoord(a);
        if (key == "b") return lex::formatCoord(b);
        if (key == "ax") return lex::formatInt(a.x);
        if (key == "ay") return lex::formatInt(a.y);
        if (key == "bx") return lex::formatInt(b.x);
        if (key == "by") return lex::formatInt(b.y);
        if (key == "width") return lex::formatInt(width);
        if (key == "height") return lex::formatInt(height);
        return {};
    });
}

std::string formatMoveItem(std::string_view tmpl, const Move& move, Side mine, int width,
                           int height) {
    return expandTemplate(tmpl, [&](std::string_view key) -> std::string {
        if (key == "coord") return lex::formatCoord(move.coord);
        if (key == "x") return lex::formatInt(move.coord.x);
        if (key == "y") return lex::formatInt(move.coord.y);
        if (key == "stone") return move.side == mine ? "1" : "2";
        if (key == "side") return move.side == Side::Black ? "B" : "W";
        if (key == "width") return lex::formatInt(width);
        if (key == "height") return lex::formatInt(height);
        return {};
    });
}

void appendLoopEntries(RequestLoop loop, std::string_view tmpl, const SearchRequest& request,
                       std::vector<std::string>& out) {
    const Position&    pos    = request.position;
    const BoardLayout& layout = pos.layout();
    const int          w      = pos.width();
    const int          h      = pos.height();
    switch (loop) {
    case RequestLoop::Wall:
        for (Coord c : layout.blocked) out.push_back(formatCoordItem(tmpl, c, w, h));
        break;
    case RequestLoop::Portal:
        for (const auto& [a, b] : layout.portals) out.push_back(formatPortalItem(tmpl, a, b, w, h));
        break;
    case RequestLoop::RootExclusion:
        for (Coord c : request.rootExclusions) out.push_back(formatCoordItem(tmpl, c, w, h));
        break;
    }
}

EncodedRequest encodeWith(const RequestTemplate& tmpl, const OptionTable& options,
                          const CapabilitiesPatch& capabilities, const SearchRequest& request) {
    if (tmpl.steps.empty()) return std::unexpected(EngineError::Unsupported);
    if (!validate(request.rules)) return std::unexpected(EngineError::Unsupported);

    const Position&    pos    = request.position;
    const BoardLayout& layout = pos.layout();
    if (!layout.extensions.empty()) return std::unexpected(EngineError::Unsupported);
    if (capabilities.rectangularBoards && !*capabilities.rectangularBoards &&
        pos.width() != pos.height()) {
        return std::unexpected(EngineError::Unsupported);
    }
    for (Coord c : request.rootExclusions) {
        if (!pos.contains(c)) return std::unexpected(EngineError::Unsupported);
    }
    // The profile declares the PV cap; an undeclared cap means single PV (ADR-13).
    if (request.multiPv < 1 || request.minSecondMoveDistance < 0) {
        return std::unexpected(EngineError::Unsupported);
    }
    if (request.multiPv > std::max(1, capabilities.maxMultiPv.value_or(0))) {
        return std::unexpected(EngineError::Unsupported);
    }

    const bool needsRule = !tmpl.rules.empty() || std::ranges::any_of(tmpl.steps, stepUsesRule);
    const std::string* ruleValue = nullptr;
    if (needsRule) {
        const RuleMapping* found = tmpl.findRule(request.rules);
        if (!found) return std::unexpected(EngineError::Unsupported);
        ruleValue = &found->value;
    } else if (!request.rules.extensions.empty()) {
        return std::unexpected(EngineError::Unsupported);
    }

    std::vector<std::string> lines;
    bool                     handledRect           = false;
    bool                     handledMaxMoves       = false;
    bool                     handledLimits         = false;
    bool                     handledTorus          = false;
    bool                     handledWalls          = false;
    bool                     handledPortals        = false;
    bool                     handledRootExclusions = false;
    bool                     handledMultiPv        = false;
    bool                     handledDistance       = false;

    const auto shouldRun = [&](const auto& step) {
        return evaluateCondition(step.condition, request) &&
               !(step.unless && evaluateCondition(*step.unless, request));
    };

    const auto markLoop = [&](RequestLoop loop) {
        if (loop == RequestLoop::Wall) handledWalls = true;
        else if (loop == RequestLoop::Portal) handledPortals = true;
        else if (loop == RequestLoop::RootExclusion) handledRootExclusions = true;
    };

    for (const RequestStep& step : tmpl.steps) {
        if (const auto* line = std::get_if<LineStep>(&step)) {
            if (!shouldRun(*line)) continue;
            if (line->condition == RequestCondition::Rect ||
                usesPlaceholder(line->line, "{height}")) {
                handledRect = true;
            }
            if (usesPlaceholder(line->line, "{max_moves}")) handledMaxMoves = true;
            if (line->condition == RequestCondition::MultiPv) handledMultiPv = true;
            if (line->condition == RequestCondition::Torus ||
                usesPlaceholder(line->line, "{torus}")) {
                handledTorus = true;
            }
            lines.push_back(expandTemplate(line->line, [&](std::string_view key) -> std::string {
                if (key == "width") return lex::formatInt(pos.width());
                if (key == "height") return lex::formatInt(pos.height());
                if (key == "rule") return ruleValue ? *ruleValue : std::string{};
                if (key == "max_moves") {
                    return request.rules.maxMoves ? lex::formatInt(*request.rules.maxMoves)
                                                  : std::string{};
                }
                if (key == "torus") return layout.torus ? "1" : "0";
                if (key == "min_second_move_distance") {
                    handledDistance = true;
                    return lex::formatInt(request.minSecondMoveDistance);
                }
                if (key == "multi_pv") return lex::formatInt(request.multiPv);
                return {};
            }));
        } else if (const auto* loop = std::get_if<ForEachStep>(&step)) {
            if (!shouldRun(*loop)) continue;
            markLoop(loop->each);
            appendLoopEntries(loop->each, loop->line, request, lines);
        } else if (const auto* lim = std::get_if<LimitsStep>(&step)) {
            if (!evaluateCondition(lim->condition, request)) continue;
            handledLimits = true;
            auto encoded  = encodeLimitLines(request.limits, options);
            if (!encoded) return encoded;
            lines.insert(lines.end(), std::make_move_iterator(encoded->begin()),
                         std::make_move_iterator(encoded->end()));
        } else if (const auto* block = std::get_if<BlockStep>(&step)) {
            if (!shouldRun(*block)) continue;
            lines.push_back(block->head);
            if (block->moveLine) {
                const auto moves = pos.moves();
                const Side mine  = moves.size() % 2 == 0 ? Side::Black : Side::White;
                for (const Move& m : moves) {
                    lines.push_back(
                        formatMoveItem(*block->moveLine, m, mine, pos.width(), pos.height()));
                }
                if (block->wallLine) {
                    handledWalls = true;
                    for (Coord c : layout.blocked) {
                        lines.push_back(
                            formatCoordItem(*block->wallLine, c, pos.width(), pos.height()));
                    }
                }
            } else if (block->each) {
                markLoop(*block->each);
                appendLoopEntries(*block->each, block->entryLine, request, lines);
            }
            lines.push_back(block->terminator);
        }
    }

    if (pos.width() != pos.height() && !handledRect) {
        return std::unexpected(EngineError::Unsupported);
    }
    if (request.rules.maxMoves && !handledMaxMoves) {
        return std::unexpected(EngineError::Unsupported);
    }
    if (hasAnyLimit(request.limits) && !handledLimits) {
        return std::unexpected(EngineError::Unsupported);
    }
    if (layout.torus && !handledTorus) return std::unexpected(EngineError::Unsupported);
    if (!layout.blocked.empty() && !handledWalls) return std::unexpected(EngineError::Unsupported);
    if (!layout.portals.empty() && !handledPortals) {
        return std::unexpected(EngineError::Unsupported);
    }
    if (!request.rootExclusions.empty() && !handledRootExclusions) {
        return std::unexpected(EngineError::Unsupported);
    }
    if (secondMove(request) && !handledDistance) return std::unexpected(EngineError::Unsupported);
    if (request.multiPv > 1 && !handledDistance && !handledMultiPv) {
        return std::unexpected(EngineError::Unsupported);
    }
    return lines;
}

}  // namespace

bool RequestTemplate::handlesRootExclusions() const noexcept {
    return std::ranges::any_of(steps, [](const RequestStep& step) {
        if (const auto* loop = std::get_if<ForEachStep>(&step)) {
            return loop->each == RequestLoop::RootExclusion;
        }
        if (const auto* block = std::get_if<BlockStep>(&step)) {
            return block->each == RequestLoop::RootExclusion;
        }
        return false;
    });
}

const RuleMapping* RequestTemplate::findRule(const Rules& target) const {
    for (const RuleMapping& mapping : rules) {
        if (mapping.board != target.board || mapping.opening != target.opening) continue;
        if (mapping.extensions.size() != target.extensions.size()) continue;
        bool match = true;
        for (const auto& [key, expected] : mapping.extensions) {
            const auto it = target.extensions.find(key);
            if (it == target.extensions.end() || format(it->second) != expected) {
                match = false;
                break;
            }
        }
        if (match) return &mapping;
    }
    return nullptr;
}

std::expected<void, std::string> checkRuleMapping(const RuleMapping& mapping) {
    if (mapping.value.empty()) return Fail("rule-map has empty value");
    if (hasControl(mapping.value)) return Fail("rule-map value holds a control character");
    for (const auto& [key, val] : mapping.extensions) {
        if (key.empty() || hasControl(key)) return Fail("rule-map has invalid extension key");
        if (val.empty() || hasControl(val)) return Fail("rule-map has invalid extension value");
    }
    return {};
}

std::expected<void, std::string> checkRequestStep(const RequestStep& step) {
    if (const auto* line = std::get_if<LineStep>(&step)) {
        static constexpr std::array<std::string_view, 4> kBase{"width", "height", "rule", "torus"};
        static constexpr std::array<std::string_view, 5> kWithMaxMoves{"width", "height", "rule",
                                                                       "torus", "max_moves"};
        static constexpr std::array<std::string_view, 5> kWithMultiPv{"width", "height", "rule",
                                                                      "torus", "multi_pv"};
        static constexpr std::array<std::string_view, 5> kWithDistance{
            "width", "height", "rule", "torus", "min_second_move_distance"};
        std::span<const std::string_view> allowed{kBase};
        if (line->condition == RequestCondition::SecondMoveBlack ||
            line->condition == RequestCondition::SecondMoveWhite) {
            allowed = kWithDistance;
        }
        if (line->condition == RequestCondition::MaxMoves) allowed = kWithMaxMoves;
        if (line->condition == RequestCondition::MultiPv) allowed = kWithMultiPv;
        return checkTemplate("line", line->line, allowed);
    }
    if (const auto* loop = std::get_if<ForEachStep>(&step)) {
        return checkTemplate("line", loop->line, loopPlaceholders(loop->each));
    }
    if (std::holds_alternative<LimitsStep>(step)) return {};
    if (const auto* block = std::get_if<BlockStep>(&step)) {
        if (block->head.empty() || hasControl(block->head)) return Fail("block has invalid head");
        if (block->terminator.empty() || hasControl(block->terminator)) {
            return Fail("block has invalid terminator");
        }
        const bool isBoard = block->moveLine.has_value() || block->wallLine.has_value();
        const bool isLoop  = block->each.has_value() || !block->entryLine.empty();
        if (isBoard && isLoop) return Fail("block cannot mix board move/wall with each/entry");
        if (isBoard) {
            if (!block->moveLine) return Fail("board block requires move template");
            static constexpr std::array<std::string_view, 7> kMove{
                "coord", "x", "y", "stone", "side", "width", "height"};
            if (auto ok = checkTemplate("move", *block->moveLine, kMove); !ok) return ok;
            if (block->wallLine) {
                if (auto ok = checkTemplate("wall", *block->wallLine,
                                            loopPlaceholders(RequestLoop::Wall));
                    !ok) {
                    return ok;
                }
            }
            return {};
        }
        if (isLoop) {
            if (!block->each) return Fail("collection block requires each=<collection>");
            return checkTemplate("entry", block->entryLine, loopPlaceholders(*block->each));
        }
        return Fail("block requires either move=... or each=... entry=...");
    }
    return Fail("unknown request step");
}

std::expected<void, std::string> checkRequestTemplate(const RequestTemplate& tmpl) {
    for (std::size_t i = 0; i < tmpl.rules.size(); ++i) {
        if (auto ok = checkRuleMapping(tmpl.rules[i]); !ok) return ok;
        for (std::size_t j = 0; j < i; ++j) {
            if (sameRuleKey(tmpl.rules[i], tmpl.rules[j])) {
                return Fail("duplicate rule-map entry");
            }
        }
    }
    bool usesRule = false;
    for (const RequestStep& step : tmpl.steps) {
        if (auto ok = checkRequestStep(step); !ok) return ok;
        if (stepUsesRule(step)) usesRule = true;
    }
    if (usesRule && tmpl.rules.empty()) {
        return Fail("request template uses {rule} but declares no rule-map");
    }
    if (!tmpl.rules.empty() && tmpl.steps.empty()) {
        return Fail("profile declares rule-map entries but no request steps");
    }
    return {};
}

EncodedRequest encodeRequest(const Profile& profile, const SearchRequest& request) {
    return encodeWith(profile.request, profile.options, profile.capabilities, request);
}

std::expected<RequestEncoder, std::string> requestEncoder(const Profile& profile) {
    if (profile.request.empty()) return RequestEncoder{};
    if (auto ok = checkRequestTemplate(profile.request); !ok) return std::unexpected(ok.error());
    RequestTemplate   tmpl         = profile.request;
    OptionTable       options      = profile.options;
    CapabilitiesPatch capabilities = profile.capabilities;
    return RequestEncoder{[tmpl = std::move(tmpl), options = std::move(options),
                           capabilities](const SearchRequest& request) {
        return encodeWith(tmpl, options, capabilities, request);
    }};
}

}  // namespace gomo::profile
