#include "gomo/core/value.hpp"

#include "gomo/core/token.hpp"

namespace gomo {
namespace {

std::string formatMove(const Move& m) {
    // Value uses absolute colours: Black is always 1 and White is always 2.
    return lex::formatCoord(m.coord) + (m.side == Side::Black ? ",1" : ",2");
}

template <typename T, typename F> std::string joinSpaced(const std::vector<T>& items, F formatOne) {
    std::string out;
    for (const T& item : items) {
        if (!out.empty()) out += ' ';
        out += formatOne(item);
    }
    return out;
}

}  // namespace

std::string format(const Value& value) {
    struct Visitor {
        std::string operator()(bool v) const { return v ? "1" : "0"; }
        std::string operator()(std::int64_t v) const { return lex::formatInt(v); }
        std::string operator()(double v) const { return lex::formatDouble(v); }
        std::string operator()(const std::string& v) const { return v; }
        std::string operator()(const Coord& v) const { return lex::formatCoord(v); }
        std::string operator()(const Move& v) const { return formatMove(v); }
        std::string operator()(const std::vector<Coord>& v) const {
            return joinSpaced(v, lex::formatCoord);
        }
        std::string operator()(const std::vector<Move>& v) const {
            return joinSpaced(v, formatMove);
        }
        std::string operator()(const Score& v) const { return lex::formatScore(v); }
    };
    return std::visit(Visitor{}, value);
}

}  // namespace gomo
