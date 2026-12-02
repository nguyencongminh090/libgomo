#include "wiring/raw_log_transport.hpp"

#include <string>
#include <utility>

namespace gomo::cli {

RawLogTransport::RawLogTransport(Transport& inner, EventQueue& queue, Generation generation,
                                 parse::LineParser parser, ExitStatus exitStatus)
    : inner_(inner), queue_(queue), generation_(generation), parser_(std::move(parser)),
      exitStatus_(std::move(exitStatus)) {}

std::expected<void, TransportError> RawLogTransport::start(TransportListener& listener) {
    // Set before the inner start creates the reader thread, so the reader sees it.
    TransportListener* expected = nullptr;
    if (!listener_.compare_exchange_strong(expected, &listener)) {
        return std::unexpected(TransportError::AlreadyStarted);
    }
    auto started = inner_.start(*this);
    if (!started) listener_.store(nullptr);
    return started;
}

std::expected<void, TransportError> RawLogTransport::writeLine(std::string_view line) {
    // One lock across record and write: two writers cannot swap their order between the queue
    // and the wire, and the record precedes any reply the write can cause (thread model rule 4).
    std::scoped_lock lock(writeMutex_);
    queue_.push(RawLine{generation_, LineDirection::Sent, std::string{line}, LineKind::Sent});
    return inner_.writeLine(line);
}

std::expected<void, TransportError> RawLogTransport::writeLines(
    std::span<const std::string_view> lines) {
    std::scoped_lock lock(writeMutex_);
    for (std::string_view line : lines) {
        queue_.push(RawLine{generation_, LineDirection::Sent, std::string{line}, LineKind::Sent});
    }
    return inner_.writeLines(lines);
}

void RawLogTransport::close() { inner_.close(); }

void RawLogTransport::onLine(std::string_view line) {
    const LineKind kind = parser_ ? lineKind(parser_(line)) : LineKind::Unparsed;
    // Recorded before forwarding, so the raw line precedes the events the adapter makes of it.
    queue_.push(RawLine{generation_, LineDirection::Received, std::string{line}, kind});
    if (TransportListener* listener = listener_.load()) listener->onLine(line);
}

void RawLogTransport::onClosed(CloseReason reason) {
    // The inner transport promises one call; the guard keeps that promise for our listener too.
    if (closedForwarded_.exchange(true)) return;
    const std::optional<int> status = exitStatus_ ? exitStatus_() : std::nullopt;
    queue_.push(Closed{generation_, reason, status});
    if (TransportListener* listener = listener_.load()) listener->onClosed(reason);
}

}  // namespace gomo::cli
