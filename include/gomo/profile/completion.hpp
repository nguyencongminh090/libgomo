// When a profile command is finished (profile layer, ADR-05 rule 3, design EP-08): a profile Until
// turned into the Command::Until predicate an adapter calls on its reader thread. Protocol-neutral:
// whether an event is an engine error reply is the caller's callback.
#pragma once

#include <functional>
#include <string_view>

#include "gomo/core/command_port.hpp"
#include "gomo/core/search_event.hpp"
#include "gomo/profile/profile.hpp"

namespace gomo::profile {

/// True if `event` is a reply to `token`: a MessageEvent or UnparsedEvent whose line starts with
/// it, or a CustomEvent whose tag equals it (so `about` matches a parsed ABOUT reply).
[[nodiscard]] bool matchesToken(const SearchEvent& event, std::string_view token);

/// Returns a Command::Until whose `done` is true on any terminal event (isTerminal), whatever
/// `until.terminal` says, so a stray move never leaves the engine Busy; on an event
/// `isErrorReply` accepts, only when `until.error` is set (an empty callback accepts none); on a
/// CustomEvent with one of `until.customTags`; and on an event that matchesToken one of
/// `until.tokens`. `done` keeps copies of both arguments and may run on any thread, so
/// `isErrorReply` must be safe to call from the adapter's reader thread.
[[nodiscard]] Command::Until completion(const Until&                            until,
                                        std::function<bool(const SearchEvent&)> isErrorReply);

}  // namespace gomo::profile
