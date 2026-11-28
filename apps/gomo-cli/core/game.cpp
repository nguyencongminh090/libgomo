#include "core/game.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <map>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <variant>

namespace gomo::cli {

namespace {

std::unexpected<GameError> fail(std::string text) {
    return std::unexpected(GameError{std::move(text)});
}

std::string sizeText(BoardSize size) {
    return std::to_string(size.width) + "x" + std::to_string(size.height);
}

// The coordinate as the user would type it; used where it may be off the board.
std::string specText(const CoordSpec& spec) {
    if (spec.form == CoordSpec::Form::Letter) {
        return columnLetters(spec.column) + std::to_string(spec.row);
    }
    return std::to_string(spec.column) + "," + std::to_string(spec.row);
}

bool onBoard(Coord c, BoardSize size) noexcept {
    return c.x >= 0 && c.x < size.width && c.y >= 0 && c.y < size.height;
}

// Letter form when on the board (the notation the UI shows), x,y otherwise.
std::string coordText(Coord c, BoardSize size) {
    return onBoard(c, size) ? formatLetter(c, size.height) : formatXy(c);
}

// Builds the position at `ply` and checks that every recorded move, the redo tail included,
// still plays on this size and layout.
std::expected<Position, GameError> replay(BoardSize size, const BoardLayout& layout,
                                          std::span<const Coord> record, int ply) {
    auto position = Position::create(size.width, size.height, layout);
    if (!position) {
        if (position.error() == PositionError::OutOfBounds) {
            return fail("a layout cell is off the " + sizeText(size) + " board");
        }
        return fail(std::string(describe(position.error())));
    }
    std::optional<Position> atPly;
    for (std::size_t i = 0; i < record.size(); ++i) {
        if (static_cast<int>(i) == ply) atPly = *position;
        if (auto played = position->play(record[i]); !played) {
            return fail("move " + std::to_string(i + 1) + " (" + coordText(record[i], size) +
                        "): " + std::string(describe(played.error())));
        }
    }
    if (!atPly) atPly = std::move(*position);
    return std::move(*atPly);
}

std::string ruleWord(BoardRule rule) {
    switch (rule) {
    case BoardRule::Freestyle: return "freestyle";
    case BoardRule::Standard: return "standard";
    case BoardRule::Renju: return "renju";
    }
    return "freestyle";
}

std::string openingWord(OpeningRule opening) {
    switch (opening) {
    case OpeningRule::FreeOpen: return "free";
    case OpeningRule::Swap1: return "swap1";
    case OpeningRule::Swap2: return "swap2";
    }
    return "free";
}

// Quoted for the tokenizer: inside quotes only `\"` and `\\` are escapes.
std::string quote(std::string_view text) {
    std::string out = "\"";
    for (char c : text) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    out += '"';
    return out;
}

bool hasLineBreak(std::string_view text) noexcept {
    return text.find_first_of("\r\n") != std::string_view::npos;
}

// Writes an extension key so the tokenizer reads it back as one word.
std::expected<std::string, GameError> keyText(const std::string& key) {
    // The parser rejects an empty key, so the script could not be loaded back.
    if (key.empty()) return fail("an extension key is empty");
    if (hasLineBreak(key)) return fail("extension key '" + key + "' holds a line break");
    if (key.find_first_of(" \t\"\\") == std::string::npos) return key;
    return quote(key);
}

// Writes a value so inferValue types it back the same, which format(Value) does not do: it
// writes a bool as 1/0 and 2.0 as 2, and leaves strings like `12` unquoted.
std::expected<std::string, GameError> valueText(const std::string& key, const Value& value) {
    return std::visit(
        [&](const auto& v) -> std::expected<std::string, GameError> {
            using T = std::decay_t<decltype(v)>;
            if constexpr (std::is_same_v<T, bool>) {
                return std::string(v ? "true" : "false");
            } else if constexpr (std::is_same_v<T, std::int64_t>) {
                return std::to_string(v);
            } else if constexpr (std::is_same_v<T, double>) {
                if (!std::isfinite(v)) return fail("extension '" + key + "' is not finite");
                char buffer[64];
                auto [end, ec] = std::to_chars(buffer, buffer + sizeof buffer, v);
                if (ec != std::errc{}) return fail("extension '" + key + "' cannot be written");
                std::string text(buffer, end);
                if (text.find_first_of(".eE") == std::string::npos) text += ".0";
                return text;
            } else if constexpr (std::is_same_v<T, std::string>) {
                if (hasLineBreak(v)) return fail("extension '" + key + "' holds a line break");
                return quote(v);
            } else if constexpr (std::is_same_v<T, Coord>) {
                // parseCoordSpec rejects signs and values at or past kMaxSide.
                if (v.x < 0 || v.y < 0 || v.x >= Position::kMaxSide || v.y >= Position::kMaxSide) {
                    return fail("extension '" + key + "' is a coordinate the script cannot hold");
                }
                return formatXy(v);
            } else {
                return fail("extension '" + key + "' has a type the script cannot hold");
            }
        },
        value);
}

// Removes `item` if present, else appends it; order is kept because BoardLayout== is
// order-sensitive and a saved script must load back equal.
template <typename T> void toggle(std::vector<T>& items, const T& item) {
    if (const auto it = std::ranges::find(items, item); it != items.end()) {
        items.erase(it);
    } else {
        items.push_back(item);
    }
}

// Command words a game script never holds (owner answer 2026-11-28), whatever their arguments.
bool isEngineOrAppCommand(std::string_view word) noexcept {
    constexpr std::string_view kWords[] = {"go",     "analyze", "stop", "cmd", "raw",
                                           "engine", "save",    "load", "quit"};
    return std::ranges::find(kWords, word) != std::end(kWords);
}

template <typename... F> struct Overloaded : F... {
    using F::operator()...;
};

}  // namespace

std::string_view describe(PositionError error) noexcept {
    switch (error) {
    case PositionError::InvalidBoardSize: return "board side must be 1..1024";
    case PositionError::OutOfBounds: return "off the board";
    case PositionError::Occupied: return "cell is occupied";
    case PositionError::Blocked: return "cell is blocked";
    }
    return "invalid position";
}

std::string_view describe(RulesError error) noexcept {
    switch (error) {
    case RulesError::InvalidMaxMoves: return "maxmoves must be a positive integer";
    }
    return "invalid rules";
}

std::string describeRules(const Rules& rules) {
    std::string out = ruleWord(rules.board);
    if (rules.opening != OpeningRule::FreeOpen) out += ", opening " + openingWord(rules.opening);
    if (rules.maxMoves) out += ", maxmoves " + std::to_string(*rules.maxMoves);
    return out;
}

static_assert(Position::kMaxSide == 1024, "update describe(PositionError::InvalidBoardSize)");

Game::Game(BoardSize size, Rules rules, Position position)
    : size_(size), rules_(std::move(rules)), position_(std::move(position)) {}

std::expected<Game, GameError> Game::create(BoardSize size, Rules rules, BoardLayout layout) {
    if (auto valid = validate(rules); !valid) { return fail(std::string(describe(valid.error()))); }
    auto position = replay(size, layout, {}, 0);
    if (!position) return std::unexpected(position.error());
    return Game(size, std::move(rules), std::move(*position));
}

std::expected<void, GameError> Game::play(Coord coord) {
    if (!position_.contains(coord)) {
        return fail(formatXy(coord) + " is off the " + sizeText(size_) + " board");
    }
    Position next = position_;
    if (auto played = next.play(coord); !played) {
        return fail(coordText(coord, size_) + ": " + std::string(describe(played.error())));
    }
    record_.resize(static_cast<std::size_t>(ply_));
    record_.push_back(coord);
    ++ply_;
    position_ = std::move(next);
    return {};
}

std::expected<void, GameError> Game::play(const CoordSpec& spec) {
    const Coord coord = resolve(spec, size_.height);
    if (!onBoard(coord, size_)) {
        return fail(specText(spec) + " is off the " + sizeText(size_) + " board");
    }
    return play(coord);
}

bool Game::undo() {
    if (!canUndo()) return false;
    return jumpTo(ply_ - 1).has_value();
}

bool Game::redo() {
    if (!canRedo()) return false;
    return jumpTo(ply_ + 1).has_value();
}

std::expected<void, GameError> Game::jumpTo(int ply) {
    if (ply < 0 || static_cast<std::size_t>(ply) > record_.size()) {
        return fail("ply must be 0.." + std::to_string(record_.size()) + ", got " +
                    std::to_string(ply));
    }
    auto position = replay(size_, layout(), record_, ply);
    if (!position) return std::unexpected(position.error());
    position_ = std::move(*position);
    ply_      = ply;
    return {};
}

std::expected<void, GameError> Game::newGame(std::optional<BoardSize> size) {
    const BoardSize next     = size.value_or(size_);
    auto            position = replay(next, layout(), {}, 0);
    if (!position) return std::unexpected(position.error());
    size_ = next;
    record_.clear();
    ply_      = 0;
    position_ = std::move(*position);
    return {};
}

std::expected<void, GameError> Game::setRules(const Rules& rules) {
    if (auto valid = validate(rules); !valid) { return fail(std::string(describe(valid.error()))); }
    rules_ = rules;
    return {};
}

std::expected<void, GameError> Game::setLayout(const BoardLayout& layout) {
    auto position = replay(size_, layout, record_, ply_);
    if (!position) return std::unexpected(position.error());
    position_ = std::move(*position);
    return {};
}

std::expected<void, GameError> Game::apply(const Action& action) {
    using Result = std::expected<void, GameError>;
    // Resolves a layout cell and checks it here, for a message that names the cell as typed.
    const auto cell = [&](const CoordSpec& spec) -> std::expected<Coord, GameError> {
        const Coord c = resolve(spec, size_.height);
        if (!onBoard(c, size_)) {
            return fail(specText(spec) + " is off the " + sizeText(size_) + " board");
        }
        return c;
    };
    return std::visit(Overloaded{
                          [&](const Play& a) -> Result { return play(a.at); },
                          [&](const Undo&) -> Result {
                              if (!undo()) return fail("nothing to undo");
                              return {};
                          },
                          [&](const Redo&) -> Result {
                              if (!redo()) return fail("nothing to redo");
                              return {};
                          },
                          [&](const NewGame& a) -> Result { return newGame(a.size); },
                          [&](const SetRule& a) -> Result {
                              Rules next    = rules_;
                              next.board    = a.board;
                              next.opening  = a.opening.value_or(OpeningRule::FreeOpen);
                              next.maxMoves = a.maxMoves;
                              return setRules(next);
                          },
                          [&](const LayoutBlock& a) -> Result {
                              const auto c = cell(a.at);
                              if (!c) return std::unexpected(c.error());
                              BoardLayout next = layout();
                              toggle(next.blocked, *c);
                              return setLayout(next);
                          },
                          [&](const LayoutTorus& a) -> Result {
                              BoardLayout next = layout();
                              next.torus       = a.on;
                              return setLayout(next);
                          },
                          [&](const LayoutPortal& a) -> Result {
                              const auto first = cell(a.a);
                              if (!first) return std::unexpected(first.error());
                              const auto second = cell(a.b);
                              if (!second) return std::unexpected(second.error());
                              if (*first == *second)
                                  return fail("a portal needs two different cells");
                              BoardLayout next = layout();
                              const auto  reversed =
                                  std::ranges::find(next.portals, std::pair{*second, *first});
                              if (reversed != next.portals.end()) {
                                  next.portals.erase(reversed);
                              } else {
                                  toggle(next.portals, std::pair{*first, *second});
                              }
                              return setLayout(next);
                          },
                          [&](const ExtSet& a) -> Result {
                              if (a.target == ExtTarget::Rule) {
                                  Rules next             = rules_;
                                  next.extensions[a.key] = a.value;
                                  return setRules(next);
                              }
                              BoardLayout next       = layout();
                              next.extensions[a.key] = a.value;
                              return setLayout(next);
                          },
                          [&](const ExtClear&) -> Result {
                              Rules nextRules = rules_;
                              nextRules.extensions.clear();
                              BoardLayout nextLayout = layout();
                              nextLayout.extensions.clear();
                              // Neither can fail: only the extension maps change.
                              if (auto r = setLayout(nextLayout); !r) return r;
                              return setRules(nextRules);
                          },
                          [&](const PlayBest&) -> Result {
                              return fail("play best needs a best move from a search");
                          },
                          [&](const auto&) -> Result { return fail("not a board command"); },
                      },
                      action);
}

std::expected<std::string, GameError> Game::save() const {
    std::string out = "# gomo-cli game script\n";
    out += "new " + std::to_string(size_.width) + " " + std::to_string(size_.height) + "\n";
    out += "rule " + ruleWord(rules_.board) + " opening " + openingWord(rules_.opening);
    if (rules_.maxMoves) out += " maxmoves " + std::to_string(*rules_.maxMoves);
    out += "\n";
    const BoardLayout& board = layout();
    if (board.torus) out += "layout torus on\n";
    for (Coord c : board.blocked) out += "layout block " + formatLetter(c, size_.height) + "\n";
    for (const auto& [a, b] : board.portals) {
        out += "layout portal " + formatLetter(a, size_.height) + " " +
               formatLetter(b, size_.height) + "\n";
    }
    const auto writeExt =
        [&](std::string_view                    target,
            const std::map<std::string, Value>& entries) -> std::expected<void, GameError> {
        for (const auto& [key, value] : entries) {
            auto k = keyText(key);
            if (!k) return std::unexpected(k.error());
            auto v = valueText(key, value);
            if (!v) return std::unexpected(v.error());
            out += "ext " + std::string(target) + " " + *k + " " + *v + "\n";
        }
        return {};
    };
    if (auto r = writeExt("rule", rules_.extensions); !r) return std::unexpected(r.error());
    if (auto r = writeExt("layout", board.extensions); !r) return std::unexpected(r.error());
    for (Coord c : record_) out += "play " + formatLetter(c, size_.height) + "\n";
    for (std::size_t i = static_cast<std::size_t>(ply_); i < record_.size(); ++i) out += "undo\n";
    return out;
}

std::expected<void, LoadError> Game::load(std::string_view script) {
    auto fresh = Game::create();
    // The default game is always valid; this guards a future change of the defaults.
    if (!fresh) return std::unexpected(LoadError{0, fresh.error().text});
    Game scratch    = std::move(*fresh);
    scratch.limits_ = limits_;
    int lineNumber  = 0;
    while (!script.empty()) {
        ++lineNumber;
        const auto       eol  = script.find('\n');
        std::string_view line = script.substr(0, eol);
        script = eol == std::string_view::npos ? std::string_view{} : script.substr(eol + 1);
        if (line.ends_with('\r')) line.remove_suffix(1);
        const auto first = line.find_first_not_of(" \t");
        if (first == std::string_view::npos || line[first] == '#') continue;
        auto       action  = parseCommand(line);
        const auto headEnd = line.find_first_of(" \t", first);
        const auto head    = line.substr(first, headEnd - first);
        // An engine or app command is refused as such even when its arguments do not parse
        // (bare `analyze` has been a parse error since CLI-08).
        if (!action && isEngineOrAppCommand(head)) {
            return std::unexpected(LoadError{lineNumber, "'" + std::string(head) +
                                                             "' is not allowed in a game script"});
        }
        if (!action) {
            return std::unexpected(LoadError{lineNumber, "column " +
                                                             std::to_string(action.error().column) +
                                                             ": " + action.error().text});
        }
        // Owner answer 2026-11-28: a script holds board commands only, never engine work.
        const bool allowed = std::visit(
            Overloaded{[](const Play&) { return true; }, [](const Undo&) { return true; },
                       [](const Redo&) { return true; }, [](const NewGame&) { return true; },
                       [](const SetRule&) { return true; }, [](const LayoutBlock&) { return true; },
                       [](const LayoutTorus&) { return true; },
                       [](const LayoutPortal&) { return true; }, [](const ExtSet&) { return true; },
                       [](const ExtClear&) { return true; }, [](const auto&) { return false; }},
            *action);
        if (!allowed) {
            // `play` is allowed, so `play best` is named in full.
            const auto  end  = line.find_first_of(" \t", first);
            std::string name = std::holds_alternative<PlayBest>(*action)
                                   ? "play best"
                                   : std::string(line.substr(first, end - first));
            return std::unexpected(
                LoadError{lineNumber, "'" + name + "' is not allowed in a game script"});
        }
        if (auto applied = scratch.apply(*action); !applied) {
            return std::unexpected(LoadError{lineNumber, applied.error().text});
        }
    }
    *this = std::move(scratch);
    return {};
}

bool Game::operator==(const Game& other) const noexcept {
    return size_ == other.size_ && rules_ == other.rules_ && limits_ == other.limits_ &&
           record_ == other.record_ && ply_ == other.ply_ && position_ == other.position_;
}

}  // namespace gomo::cli
