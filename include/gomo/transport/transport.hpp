#pragma once

#include <expected>
#include <span>
#include <string_view>

namespace gomo {

/// Why a transport ended, reported once through TransportListener::onClosed.
enum class CloseReason {
    Eof,          ///< The peer ended its output.
    Requested,    ///< close() was called.
    LineTooLong,  ///< A received line exceeded the configured limit.
    IoError,      ///< The underlying stream failed.
};

/// Why start() or writeLine() failed.
enum class TransportError {
    NotStarted,      ///< writeLine() was called before start().
    AlreadyStarted,  ///< start() was called a second time.
    Closed,          ///< The transport was closed; nothing more can be sent.
    InvalidLine,     ///< The line contains a newline and would break framing.
    IoError,         ///< The underlying stream, pipe or spawn failed.
};

/// Receives what the peer sends. Implementations call it from their own reader thread,
/// never concurrently with themselves, and never after onClosed.
class TransportListener {
  public:
    virtual ~TransportListener() = default;

    /// One received line, without its terminator. May be empty.
    virtual void onLine(std::string_view line) = 0;

    /// Called exactly once per started transport, when it ends for any reason.
    virtual void onClosed(CloseReason reason) = 0;
};

/// A line-oriented, full-duplex text channel to a peer (an engine). It knows nothing about
/// what the lines mean; a parser sits on top.
class Transport {
  public:
    virtual ~Transport() = default;

    /// Begins delivering received lines to `listener`, which must outlive the transport.
    [[nodiscard]] virtual std::expected<void, TransportError> start(
        TransportListener& listener) = 0;

    /// Sends one line; the terminator is added by the transport. Safe to call from any thread.
    [[nodiscard]] virtual std::expected<void, TransportError> writeLine(std::string_view line) = 0;

    /// Sends `lines` as one unit, in order; each line gets its terminator. The default writes them
    /// one by one with writeLine (another thread's line may land between them); a transport that
    /// can do better overrides it so the unit is atomic against other writers and, where the peer
    /// takes one command per call (a Worker), reaches it in one call. A line with a newline fails
    /// with InvalidLine and nothing is sent (the default may already have sent earlier lines).
    [[nodiscard]] virtual std::expected<void, TransportError> writeLines(
        std::span<const std::string_view> lines) {
        for (std::string_view line : lines) {
            if (auto sent = writeLine(line); !sent) return sent;
        }
        return {};
    }

    /// Stops the transport. Idempotent. After it returns, writeLine fails with Closed and the
    /// listener gets no further lines.
    virtual void close() = 0;
};

}  // namespace gomo
