#include "gomo/core/line_shape.hpp"

#include <array>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gomo::grammar {
namespace {

// The same blank set lex::splitLexemes uses.
constexpr std::string_view kBlanks = " \t\r\n";

constexpr std::array<Tier, 3> kTiers{Tier::Terminal, Tier::User, Tier::Builtin};

bool isBlank(char c) { return kBlanks.find(c) != std::string_view::npos; }

bool isSplit(char c, std::string_view separators) {
    return isBlank(c) || separators.find(c) != std::string_view::npos;
}

std::string_view trimBlanks(std::string_view s) {
    while (!s.empty() && isBlank(s.front())) s.remove_prefix(1);
    while (!s.empty() && isBlank(s.back())) s.remove_suffix(1);
    return s;
}

// Position of `tier` in ShapeSet::tiers_; empty for Fallback or an out-of-range value.
std::optional<std::size_t> tierIndex(Tier tier) {
    switch (tier) {
    case Tier::Terminal: return 0;
    case Tier::User: return 1;
    case Tier::Builtin: return 2;
    case Tier::Fallback: return std::nullopt;
    }
    return std::nullopt;
}

// The text after the head of `shape` in the trimmed line `view`; empty when the head does not
// fit. Works on views only, so a failed head costs no allocation.
std::optional<std::string_view> matchHead(const LineShape& shape, std::string_view view) {
    switch (shape.head) {
    case HeadKind::None: return view;
    case HeadKind::Keyword: {
        std::size_t end = 0;
        while (end < view.size() && !isSplit(view[end], shape.separators)) ++end;
        if (view.substr(0, end) != shape.headText) return std::nullopt;
        return view.substr(end);
    }
    case HeadKind::Prefix:
        if (!view.starts_with(shape.headText)) return std::nullopt;
        return view.substr(shape.headText.size());
    }
    return std::nullopt;
}

std::optional<ShapeMatch> matchPattern(const LineShape& shape, std::string_view line) {
    const std::optional<std::string_view> remainder = matchHead(shape, trimBlanks(line));
    if (!remainder) return std::nullopt;

    ShapeMatch match{line, {}};
    if (shape.slots.empty()) {
        // No slots: only blanks and separators may follow; checked without a split.
        for (const char c : *remainder) {
            if (!isSplit(c, shape.separators)) return std::nullopt;
        }
        return match;
    }

    const std::vector<lex::Lexeme> lexemes = lex::splitLexemes(*remainder, shape.separators);
    match.slots.reserve(shape.slots.size());
    std::size_t next = 0;
    for (const Slot& slot : shape.slots) {
        if (slot.kind == lex::TokenKind::Text) {
            std::string_view rest{};
            if (next < lexemes.size()) rest = lex::restOfLine(*remainder, lexemes[next].column);
            std::optional<Record> record{};
            if (slot.record) {
                record = readRecord(*slot.record, rest);  // Views into the caller's line.
                if (!record) return std::nullopt;
            }
            match.slots.push_back(SlotValue{
                slot.name, lex::Token{lex::TokenKind::Text, std::string{rest}}, std::move(record)});
            next = lexemes.size();
            continue;
        }
        if (next >= lexemes.size()) return std::nullopt;
        std::optional<lex::Token> token = lex::parseToken(slot.kind, lexemes[next].text);
        if (!token) return std::nullopt;
        match.slots.push_back(SlotValue{slot.name, std::move(*token)});
        ++next;
    }
    // Exact arity: nothing may be left after the last slot.
    if (next < lexemes.size()) return std::nullopt;
    return match;
}

// The event of `shape` for `line`, or empty when the shape does not match.
std::optional<SearchEvent> tryShape(const LineShape& shape, std::string_view line) {
    if (shape.custom) return shape.custom(line);
    std::optional<ShapeMatch> match = matchPattern(shape, line);
    if (!match) return std::nullopt;
    return shape.toEvent(*match);
}

std::expected<void, std::string> fail(const LineShape& shape, std::string_view reason) {
    return std::unexpected("shape '" + shape.name + "': " + std::string{reason});
}

}  // namespace

const lex::Token* ShapeMatch::find(std::string_view name) const {
    for (const SlotValue& slot : slots) {
        if (slot.name == name) return &slot.token;
    }
    return nullptr;
}

const Record* ShapeMatch::record(std::string_view name) const {
    for (const SlotValue& slot : slots) {
        if (slot.name == name) return slot.record ? &*slot.record : nullptr;
    }
    return nullptr;
}

ShapeBuilder::ShapeBuilder(std::string name) { shape_.name = std::move(name); }

ShapeBuilder& ShapeBuilder::keyword(std::string word) {
    shape_.head     = HeadKind::Keyword;
    shape_.headText = std::move(word);
    return *this;
}

ShapeBuilder& ShapeBuilder::prefix(std::string text) {
    shape_.head     = HeadKind::Prefix;
    shape_.headText = std::move(text);
    return *this;
}

ShapeBuilder& ShapeBuilder::slot(std::string name, lex::TokenKind kind) {
    shape_.slots.push_back(Slot{std::move(name), kind});
    return *this;
}

ShapeBuilder& ShapeBuilder::record(std::string name, RecordSpec spec) {
    shape_.slots.push_back(Slot{std::move(name), lex::TokenKind::Text, std::move(spec)});
    return *this;
}

ShapeBuilder& ShapeBuilder::separators(std::string chars) {
    shape_.separators = std::move(chars);
    return *this;
}

LineShape ShapeBuilder::map(ShapeMapper mapper) const {
    LineShape shape = shape_;
    shape.toEvent   = std::move(mapper);
    return shape;
}

LineShape ShapeBuilder::emit(SearchEvent event) const {
    return map([event = std::move(event)](const ShapeMatch&) { return event; });
}

LineShape customShape(std::string name, LineMatcher matcher) {
    LineShape shape{};
    shape.name   = std::move(name);
    shape.custom = std::move(matcher);
    return shape;
}

std::expected<void, std::string> checkShape(const LineShape& shape) {
    if (shape.name.empty()) return fail(shape, "the name is empty");
    if (shape.custom) {
        if (shape.head != HeadKind::None || !shape.slots.empty() || !shape.separators.empty() ||
            shape.toEvent) {
            return fail(shape, "a custom shape takes no head, slots, separators or mapper");
        }
        return {};
    }
    if (!shape.toEvent) return fail(shape, "no mapper and no custom matcher");
    if (shape.head != HeadKind::None && shape.headText.empty()) {
        return fail(shape, "the head text is empty");
    }
    if (shape.head == HeadKind::Keyword &&
        (shape.headText.find_first_of(kBlanks) != std::string::npos ||
         shape.headText.find_first_of(shape.separators) != std::string::npos)) {
        return fail(shape, "the keyword contains a blank or a separator");
    }
    if (shape.head == HeadKind::None && shape.slots.empty()) {
        return fail(shape, "no head and no slots");
    }
    for (std::size_t i = 0; i < shape.slots.size(); ++i) {
        const Slot& slot = shape.slots[i];
        if (slot.name.empty()) return fail(shape, "a slot name is empty");
        for (std::size_t j = 0; j < i; ++j) {
            if (shape.slots[j].name == slot.name) {
                return fail(shape, "two slots are called '" + slot.name + "'");
            }
        }
        if (slot.record) {
            if (slot.kind != lex::TokenKind::Text) {
                return fail(shape, "Record slot '" + slot.name + "' must have kind Text");
            }
            if (const auto checked = checkRecordSpec(*slot.record); !checked) {
                return fail(shape, "Record slot '" + slot.name + "': " + checked.error());
            }
        }
        if (slot.kind == lex::TokenKind::Text && i + 1 != shape.slots.size()) {
            return fail(shape, "Text slot '" + slot.name + "' is not the last slot");
        }
    }
    return {};
}

std::optional<ShapeMatch> matchShape(const LineShape& shape, std::string_view line) {
    if (shape.custom) return std::nullopt;
    return matchPattern(shape, line);
}

std::expected<void, std::string> ShapeSet::add(Tier tier, LineShape shape) {
    const std::optional<std::size_t> index = tierIndex(tier);
    if (!index) return fail(shape, "the Fallback tier takes no shapes");
    if (auto checked = checkShape(shape); !checked) return checked;
    tiers_[*index].push_back(std::move(shape));
    return {};
}

ShapeResult ShapeSet::match(std::string_view line) const {
    // A User or Builtin mapper may return a terminal event; allowed, since the tiers already keep
    // any custom rule from turning a terminal line into a non-terminal event (ADR-02).
    for (const Tier tier : kTiers) {
        const std::vector<LineShape>& shapes = tiers_[*tierIndex(tier)];
        for (std::size_t i = 0; i < shapes.size(); ++i) {
            if (std::optional<SearchEvent> event = tryShape(shapes[i], line)) {
                return ShapeResult{std::move(*event), tier, i};
            }
        }
    }
    // Tier 4, the generic typed line: the raw line plus guessed tokens (ADR-04 rules 4 and 6).
    UnparsedEvent unparsed{std::string{line}, lex::guessTokens(line)};
    return ShapeResult{std::move(unparsed), Tier::Fallback, 0};
}

SearchEvent ShapeSet::parse(std::string_view line) const { return match(line).event; }

std::size_t ShapeSet::size(Tier tier) const {
    const std::optional<std::size_t> index = tierIndex(tier);
    return index ? tiers_[*index].size() : 0;
}

}  // namespace gomo::grammar
