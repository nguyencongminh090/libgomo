#include "gomo/profile/completion.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <variant>

namespace gomo::profile {

bool matchesToken(const SearchEvent& event, std::string_view token) {
    if (const auto* m = std::get_if<MessageEvent>(&event)) return m->text.starts_with(token);
    if (const auto* u = std::get_if<UnparsedEvent>(&event)) return u->line.starts_with(token);
    if (const auto* c = std::get_if<CustomEvent>(&event)) return c->tag == token;
    return false;
}

Command::Until completion(const Until&                            until,
                          std::function<bool(const SearchEvent&)> isErrorReply) {
    return Command::Until{[until, isErrorReply = std::move(isErrorReply)](const SearchEvent& e) {
        // A terminal event always ends it, so a stray move never leaves Busy (EP-05 trap).
        if (isTerminal(e)) return true;
        if (until.error && isErrorReply && isErrorReply(e)) return true;
        if (const auto* c = std::get_if<CustomEvent>(&e)) {
            if (std::ranges::contains(until.customTags, c->tag)) return true;
        }
        return std::ranges::any_of(until.tokens,
                                   [&e](const std::string& t) { return matchesToken(e, t); });
    }};
}

}  // namespace gomo::profile
