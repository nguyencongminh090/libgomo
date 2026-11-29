#include "core/protocol.hpp"

#include <utility>

namespace gomo::cli {

bool ProtocolCommands::supports(const Rules&) const { return true; }

std::expected<Command, EngineError> ProtocolCommands::extension(const profile::CommandDef&,
                                                                std::span<const Value>,
                                                                const SearchRequest&) const {
    return std::unexpected(EngineError::Unsupported);
}

RequestSink::RequestSink(EventQueue& queue, Generation generation, std::uint64_t requestId)
    : queue_(queue), generation_(generation), requestId_(requestId) {}

void RequestSink::onEvent(const SearchEvent& event) {
    // GomocupEngine calls the predicate and then onEvent for the same event on one thread, so
    // the flag set by the predicate belongs to this event.
    const bool last = accepted_.exchange(false) || isTerminal(event);
    queue_.push(EngineEvent{generation_, requestId_, event, last});
}

RequestSink::Predicate RequestSink::until(Predicate done, Predicate afterCancel) {
    return [this, done = std::move(done),
            afterCancel = std::move(afterCancel)](const SearchEvent& event) {
        bool end = false;
        if (cancelled_.load()) {
            // A thinking engine still owes its move after YXSTOP; only that move or the nudge
            // reply proves the engine is idle again (AUD-08: ABOUT is dropped while thinking).
            end = isTerminal(event) || (afterCancel && afterCancel(event));
        } else {
            end = done ? done(event) : isTerminal(event);
        }
        if (end) accepted_.store(true);
        return end;
    };
}

}  // namespace gomo::cli
