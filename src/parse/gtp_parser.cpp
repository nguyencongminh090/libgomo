#include "gomo/parse/gtp_parser.hpp"

#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include "gomo/core/line_shape.hpp"
#include "gomo/core/token.hpp"

namespace gomo::parse {
namespace {

constexpr int kMaxLetterWidth = 625;  // 25 single + 25 * 24 double-letter columns, as the engine

bool isBlank(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

bool equalsIgnoreCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    return true;
}

// GTP keeps `inf` and `nan` readable here (unlike lex::parseDouble): such a winrate leaves its
// entry valid and is dropped by the 0..1 range check, as before (GRAM-07 decides GRAM-01's point).
std::optional<double> parseRate(std::string_view s) {
    double v{};
    auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (s.empty() || ec != std::errc{} || p != s.data() + s.size()) return std::nullopt;
    return v;
}

constexpr std::string_view kColumns = "ABCDEFGHJKLMNOPQRSTUVWXYZ";  // no I

/// Column index 0..24 of one letter, or -1.
int letterIndex(char c) {
    auto up = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    auto at = kColumns.find(up);
    return at == std::string_view::npos ? -1 : static_cast<int>(at);
}

bool onBoard(Coord c, int width, int height) {
    return c.x >= 0 && c.y >= 0 && c.x < width && c.y < height;
}

bool isSkippedAnalyzeKey(std::string_view w) {
    return w == "scoreMean" || w == "scoreStdev" || w == "scoreLead" || w == "prior" ||
           w == "lcb" || w == "utilityLcb" || w == "weight" || w == "isSymmetryOf";
}

// The head of an analyze line: the first word is exactly `info`. No mapper: only matchShape
// uses it, and the board size is a per-call argument a mapper could not capture.
const grammar::LineShape& analyzeShape() {
    static const grammar::LineShape shape{.name     = "gtp-analyze",
                                          .head     = grammar::HeadKind::Keyword,
                                          .headText = "info",
                                          .slots    = {{"entries", lex::TokenKind::Text}}};
    return shape;
}

// Parses one `info` entry (lexemes after `info`, before the next `info`); nullopt if malformed.
std::optional<Candidate> parseGtpAnalyzeEntry(std::span<const lex::Lexeme> entry, int width,
                                              int height) {
    Candidate             cand;
    bool                  sawField   = false;
    bool                  hasUtility = false;
    std::optional<double> rawWinrate;

    for (std::size_t i = 0; i < entry.size(); ++i) {
        std::string_view w = entry[i].text;
        if (w == "move") {
            if (i + 1 >= entry.size()) return std::nullopt;
            auto vertex = parseGtpVertex(entry[++i].text, width, height);
            if (!vertex) return std::nullopt;
            if (auto* coord = std::get_if<Coord>(&*vertex)) {
                cand.move = *coord;
            } else if (std::holds_alternative<GtpPass>(*vertex)) {
                cand.move.reset();
            } else {
                return std::nullopt;
            }
            sawField = true;
        } else if (w == "visits") {
            if (i + 1 >= entry.size()) return std::nullopt;
            auto v = lex::parseInt(entry[++i].text);
            if (!v || *v < 0) return std::nullopt;
            cand.visits = *v;
            sawField    = true;
        } else if (w == "winrate") {
            if (i + 1 >= entry.size()) return std::nullopt;
            auto v = parseRate(entry[++i].text);
            if (!v) return std::nullopt;
            rawWinrate = *v;
            sawField   = true;
        } else if (w == "order") {
            if (i + 1 >= entry.size()) return std::nullopt;
            // Int, not Natural: `-0` is rank 1. INT_MAX and above have no int rank.
            auto ord = lex::parseInt(entry[++i].text);
            if (!ord || *ord < 0 || *ord >= std::numeric_limits<int>::max()) {
                return std::nullopt;
            }
            cand.rank = static_cast<int>(*ord) + 1;
            sawField  = true;
        } else if (w == "pv") {
            cand.principalVariation.clear();
            while (i + 1 < entry.size() && entry[i + 1].text != "pvVisits" &&
                   entry[i + 1].text != "pvEdgeVisits") {
                auto vertex = parseGtpVertex(entry[++i].text, width, height);
                if (!vertex) return std::nullopt;
                auto* coord = std::get_if<Coord>(&*vertex);
                if (!coord) break;
                cand.principalVariation.push_back(*coord);
            }
            sawField = true;
        } else if (w == "pvVisits" || w == "pvEdgeVisits") {
            while (i + 1 < entry.size() && lex::parseInt(entry[i + 1].text)) ++i;
        } else if (w == "utility") {
            hasUtility = true;
            if (i + 1 < entry.size()) ++i;
        } else if (isSkippedAnalyzeKey(w)) {
            if (i + 1 < entry.size()) ++i;
        }
    }
    if (!sawField) return std::nullopt;
    if (rawWinrate) {
        double scaled = hasUtility ? *rawWinrate : *rawWinrate / 10000.0;
        if (std::isfinite(scaled) && scaled >= 0.0 && scaled <= 1.0) {
            cand.winrate = scaled == 0.0 ? 0.0 : scaled;
        }
    }
    return cand;
}

}  // namespace

std::optional<GtpResponseHeader> parseGtpResponseHeader(std::string_view line) {
    if (line.empty() || (line.front() != '=' && line.front() != '?')) return std::nullopt;
    GtpResponseHeader header;
    header.ok = line.front() == '=';
    line.remove_prefix(1);
    std::size_t digits = 0;
    while (digits < line.size() && line[digits] >= '0' && line[digits] <= '9') ++digits;
    if (digits > 9) return std::nullopt;
    if (digits > 0) {
        header.id = lex::parseNatural(line.substr(0, digits));
        line.remove_prefix(digits);
    }
    // GTP: marker, optional id, then a space or the end of the line. `=== x ===` is free text.
    if (!line.empty() && !isBlank(line.front())) return std::nullopt;
    if (!line.empty() && line.front() == ' ') line.remove_prefix(1);
    header.body = std::string{lex::restOfLine(line, 0)};
    return header;
}

std::optional<GtpVertex> parseGtpVertex(std::string_view text, int width, int height) {
    if (width <= 0 || height <= 0) return std::nullopt;
    while (!text.empty() && isBlank(text.front())) text.remove_prefix(1);
    text = lex::restOfLine(text, 0);
    if (text.size() < 2) return std::nullopt;
    if (equalsIgnoreCase(text, "pass") || equalsIgnoreCase(text, "pss")) {
        return GtpVertex{GtpPass{}};
    }
    if (equalsIgnoreCase(text, "resign")) return GtpVertex{GtpResign{}};

    if (text.front() == '(') {
        if (text.back() != ')') return std::nullopt;
        text       = text.substr(1, text.size() - 2);
        auto comma = text.find(',');
        if (comma == std::string_view::npos) return std::nullopt;
        auto x = lex::parseInt(text.substr(0, comma));
        auto y = lex::parseInt(text.substr(comma + 1));
        // Compared as std::int64_t, so a value beyond int is off the board, not truncated.
        if (!x || !y || *x < 0 || *x >= width || *y < 0 || *y >= height) return std::nullopt;
        return GtpVertex{Coord{static_cast<int>(*x), static_cast<int>(*y)}};
    }

    if (width > kMaxLetterWidth) return std::nullopt;
    int x = letterIndex(text[0]);
    if (x < 0) return std::nullopt;
    text.remove_prefix(1);
    if (std::isalpha(static_cast<unsigned char>(text.front()))) {
        int second = letterIndex(text.front());
        if (second < 0) return std::nullopt;
        x = (x + 1) * 25 + second;
        text.remove_prefix(1);
    }
    auto row = lex::parseInt(text);
    // Range-checked before the subtraction, so no row can overflow it.
    if (!row || *row < 1 || *row > height || x >= width) return std::nullopt;
    return GtpVertex{Coord{x, height - static_cast<int>(*row)}};
}

std::optional<std::string> formatGtpVertex(Coord coord, int width, int height) {
    if (width <= 0 || height <= 0 || width > kMaxLetterWidth || !onBoard(coord, width, height))
        return std::nullopt;
    std::string out;
    if (coord.x <= 24) {
        out += kColumns[static_cast<std::size_t>(coord.x)];
    } else {
        out += kColumns[static_cast<std::size_t>(coord.x / 25 - 1)];
        out += kColumns[static_cast<std::size_t>(coord.x % 25)];
    }
    out += std::to_string(height - coord.y);
    return out;
}

SearchEvent parseGtpAnalyzeLine(std::string_view line, int width, int height) {
    auto unparsed = [&] { return SearchEvent{UnparsedEvent{std::string{line}}}; };
    if (!grammar::matchShape(analyzeShape(), line)) return unparsed();
    auto words = lex::splitLexemes(line);

    InfoEvent   info;
    std::size_t pos = 0;
    while (pos < words.size()) {
        std::size_t next = pos + 1;
        while (next < words.size() && words[next].text != "info") ++next;
        std::span<const lex::Lexeme> entry(words.data() + pos + 1, next - pos - 1);
        auto                         cand = parseGtpAnalyzeEntry(entry, width, height);
        if (!cand) {
            if (info.candidates.empty()) return unparsed();
            break;
        }
        info.candidates.push_back(std::move(*cand));
        pos = next;
    }

    const Candidate* summary   = nullptr;
    bool             anyRanked = false;
    for (const Candidate& c : info.candidates) {
        if (c.rank) {
            anyRanked = true;
            if (*c.rank == 1 && !summary) summary = &c;
        }
    }
    if (!anyRanked && !info.candidates.empty()) summary = &info.candidates.front();
    if (summary) info.principalVariation = summary->principalVariation;
    return info;
}

FrameKind gtpReplyFrame() {
    return FrameKind{
        "gtp-reply",
        codeLine("gtp-header",
                 [](std::string_view l) { return parseGtpResponseHeader(l).has_value(); }),
        {codeLine("gtp-body", [](std::string_view l) { return !l.empty(); })},
        codeLine("gtp-blank", [](std::string_view l) { return l.empty(); })};
}

std::optional<GtpReply> readGtpReply(const Frame& frame) {
    std::optional<GtpResponseHeader> header = parseGtpResponseHeader(frame.open);
    if (!header) return std::nullopt;
    GtpReply reply{header->ok, header->id, std::move(header->body)};
    // Same joining as GtpEngine's reply text: no `\n` while the text is still empty.
    for (const std::string& line : frame.body) {
        if (!reply.text.empty()) reply.text += '\n';
        reply.text += line;
    }
    return reply;
}

}  // namespace gomo::parse
