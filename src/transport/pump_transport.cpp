// Thread-free transport for single-thread hosts (transport layer, ADR-06).
#include "gomo/transport/pump_transport.hpp"

#include <utility>

namespace gomo {

namespace {

bool hasNewline(std::string_view line) { return line.find_first_of("\r\n") != line.npos; }

}  // namespace

PumpTransport::PumpTransport(WriteFn write) : write_(std::move(write)) {}

PumpTransport::~PumpTransport() { close(); }

std::expected<void, TransportError> PumpTransport::start(TransportListener& listener) {
    if (closed_) return std::unexpected(TransportError::Closed);
    if (started_) return std::unexpected(TransportError::AlreadyStarted);
    listener_ = &listener;
    started_  = true;
    return {};
}

std::expected<void, TransportError> PumpTransport::writeLine(std::string_view line) {
    if (closed_) return std::unexpected(TransportError::Closed);
    if (!started_) return std::unexpected(TransportError::NotStarted);
    if (hasNewline(line)) return std::unexpected(TransportError::InvalidLine);
    if (!write_) return std::unexpected(TransportError::IoError);
    return write_(line);
}

std::expected<void, TransportError> PumpTransport::writeLines(
    std::span<const std::string_view> lines) {
    if (closed_) return std::unexpected(TransportError::Closed);
    if (!started_) return std::unexpected(TransportError::NotStarted);
    for (std::string_view line : lines) {
        if (hasNewline(line)) return std::unexpected(TransportError::InvalidLine);
    }
    for (std::string_view line : lines) {
        if (auto sent = writeLine(line); !sent) return sent;
    }
    return {};
}

void PumpTransport::close() {
    if (closed_) return;
    closed_ = true;
    queue_.clear();
    notifyClosed(CloseReason::Requested);
}

void PumpTransport::feed(std::string_view line) {
    if (closed_ || endQueued_) return;
    queue_.emplace_back(line);
}

void PumpTransport::feedClosed(CloseReason reason) {
    if (closed_ || endQueued_) return;
    endQueued_ = true;
    endReason_ = reason;
}

std::size_t PumpTransport::pump() {
    if (!started_ || pumping_) return 0;
    pumping_            = true;
    std::size_t counted = 0;
    // Each line is moved out before the callback: the listener may feed or close meanwhile.
    while (!closed_ && !queue_.empty()) {
        std::string line = std::move(queue_.front());
        queue_.pop_front();
        ++counted;
        listener_->onLine(line);
    }
    if (!closed_ && endQueued_) {
        closed_ = true;
        notifyClosed(endReason_);
    }
    pumping_ = false;
    return counted;
}

// Reports the end to a started listener exactly once.
void PumpTransport::notifyClosed(CloseReason reason) {
    if (!started_ || closedNotified_) return;
    closedNotified_ = true;
    listener_->onClosed(reason);
}

}  // namespace gomo
