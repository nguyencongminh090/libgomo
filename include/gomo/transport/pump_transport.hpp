#pragma once

#include <cstddef>
#include <deque>
#include <expected>
#include <functional>
#include <span>
#include <string>
#include <string_view>

#include "gomo/transport/transport.hpp"

namespace gomo {

/// A Transport for a host that runs the engine on its own thread and has no reader thread (a
/// browser Web Worker around a WASM engine, ADR-06). Creates no thread and takes no lock: every
/// call must come from the host thread.
///
/// Pump contract: the host hands the engine each line through the write callback, and gives back
/// what the engine printed with feed(). Fed lines are only queued; the listener runs on pump(),
/// never inside writeLine(), start(), feed() or the write callback. So a sink may call
/// startSearch(), execute() or stop() from an event callback: the call writes through the
/// callback and returns, and the answer arrives on a later pump(). This is what a transport that
/// answers inside writeLine() cannot offer, since the sink would re-enter the adapter that is
/// still writing.
class PumpTransport final : public Transport {
  public:
    /// Sends one line (no terminator) to the engine. It may call feed() for what the engine
    /// printed at once. Returning an error makes writeLine() fail with it.
    using WriteFn = std::function<std::expected<void, TransportError>(std::string_view line)>;

    /// Binds the callback that carries lines to the engine. Reads nothing until start().
    explicit PumpTransport(WriteFn write);

    /// Closes the transport (the listener, if started, gets onClosed(Requested) once).
    ~PumpTransport() override;

    PumpTransport(const PumpTransport&)            = delete;
    PumpTransport& operator=(const PumpTransport&) = delete;

    /// Remembers `listener`, which must outlive the transport. Fails with AlreadyStarted, or
    /// Closed after close(). Lines fed earlier wait for pump().
    [[nodiscard]] std::expected<void, TransportError> start(TransportListener& listener) override;
    /// Passes the line to the write callback. Fails with NotStarted, Closed, InvalidLine (a
    /// newline in the line) or the callback's error. Never calls the listener.
    [[nodiscard]] std::expected<void, TransportError> writeLine(std::string_view line) override;
    /// Checks every line first (a newline sends nothing), then writes them in order. Stops at
    /// the first callback error.
    [[nodiscard]] std::expected<void, TransportError> writeLines(
        std::span<const std::string_view> lines) override;
    /// Stops the transport and drops queued lines. The listener gets onClosed(Requested) once
    /// if the transport was started, possibly from inside one of its own callbacks. Idempotent.
    void close() override;

    /// Queues one line the engine printed (without terminator). Ignored after close().
    void feed(std::string_view line);

    /// Queues the end of the engine's output; after the lines already queued, pump() reports
    /// onClosed(reason) once. Ignored after close() or a second call.
    void feedClosed(CloseReason reason = CloseReason::Eof);

    /// Delivers the queued lines to the listener in order, including lines queued meanwhile by
    /// the listener's own calls (its writes answer through feed()). Returns the number of lines
    /// delivered. Does nothing before start(). A pump() called from a listener callback returns
    /// 0 at once; the outer pump() goes on.
    std::size_t pump();

    /// Number of lines waiting for pump().
    [[nodiscard]] std::size_t pending() const noexcept { return queue_.size(); }

  private:
    void notifyClosed(CloseReason reason);

    WriteFn                 write_;
    TransportListener*      listener_{nullptr};
    std::deque<std::string> queue_;
    bool                    started_{false};
    bool                    closed_{false};
    bool                    closedNotified_{false};
    bool                    endQueued_{false};
    bool                    pumping_{false};
    CloseReason             endReason_{CloseReason::Eof};
};

}  // namespace gomo
