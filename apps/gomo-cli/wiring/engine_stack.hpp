// One Gomocup engine stack (wiring layer, planning gomo-cli "Module layout" and "Teardown"):
// ProcessTransport -> RawLogTransport -> GomocupEngine -> DeadlineEngine, plus the request
// sinks and the protocol commands, behind the core's EngineLink.
//
// Threads: the ProcessTransport reader thread runs the decorator, the adapter, the Until
// predicates, the sinks and a force-queued command's write; the DeadlineEngine watchdog thread
// writes YXSTOP and delivers the timeout error. Both only push onto the EventQueue. The UI thread
// builds, uses and destroys the stack. Lock order (outer to inner): DeadlineEngine / GomocupEngine
// locks -> RawLogTransport write lock -> queue lock (leaf) or ProcessTransport write lock.
//
// Teardown (UI thread, in the destructor): close the transport first, which joins the reader
// after onClosed; then DeadlineEngine (joins the watchdog), GomocupEngine, the decorator, the
// process, the protocol and last the sinks, so no engine thread can reach a freed object.
#pragma once

#include <cstdint>
#include <deque>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/cli_args.hpp"
#include "core/event_queue.hpp"
#include "core/protocol.hpp"
#include "gomo/engine/deadline_engine.hpp"
#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/parse/line_parser.hpp"
#include "gomo/process/process_transport.hpp"
#include "gomo/profile/profile.hpp"
#include "gomo/transport/transport.hpp"
#include "wiring/gomocup_protocol.hpp"
#include "wiring/raw_log_transport.hpp"

namespace gomo::cli {

/// What one engine stack is built from.
struct EngineStackOptions {
    Protocol                protocol{Protocol::Gomocup};  ///< Protocol adapter to instantiate.
    ProcessOptions          process{};                    ///< How to launch the engine.
    DeadlineEngine::Options deadline{};                   ///< Grace of the search deadline.
    parse::LineParser       extraParser{};  ///< Tried before the built-in parsers (CLI-09).
    GomocupFrames           frames{};       ///< Profile frames; Gomocup only (EP-10).
    Capabilities            capabilities{GomocupEngine::defaultCapabilities()};  ///< Gomocup only.
    profile::OptionTable    profileOptions{};  ///< Settings and limit mappings; Gomocup only.
    profile::FatalErrorMatcher fatalError{};   ///< Fatal ERROR matcher; Gomocup only (ADR-08).
    RequestEncoder    requestEncoder{};        ///< Profile request encoder; Gomocup only (ADR-09).
    encode::BlockRule blocks{encode::gomocupBlocks()};  ///< Unit block rule; Gomocup only.
};

/// The running Gomocup engine of one generation. Not copyable; UI thread only (engine threads
/// reach it only through the sinks it owns).
class EngineStack final : public EngineLink {
  public:
    /// Spawns the engine and starts reading. Every queue item carries `generation`. Errors: one
    /// line naming the program when the transport or the adapter cannot start.
    [[nodiscard]] static std::expected<std::unique_ptr<EngineStack>, std::string> open(
        EventQueue& queue, Generation generation, EngineStackOptions options);

    /// Closes the transport (blocks until the child is reaped), then destroys the rest in the
    /// order given at the top of this file.
    ~EngineStack() override;
    EngineStack(const EngineStack&)            = delete;
    EngineStack& operator=(const EngineStack&) = delete;

    /// The DeadlineEngine over the adapter.
    [[nodiscard]] EnginePort& engine() override { return deadline_; }
    /// The DeadlineEngine's CommandPort.
    [[nodiscard]] CommandPort& commands() override { return deadline_; }
    /// The Gomocup commands.
    [[nodiscard]] const ProtocolCommands& protocol() const override { return protocol_; }
    /// Creates a sink owned by this stack until it is destroyed. UI thread.
    [[nodiscard]] RequestSink& newSink(std::uint64_t requestId) override;
    /// True for DeadlineEngine's ErrorEvent "engine did not answer" (its documented text).
    [[nodiscard]] bool isNoAnswer(const SearchEvent& event) const override;
    /// The child's exit status once it has been reaped; empty before.
    [[nodiscard]] std::optional<int> exitStatus() const noexcept { return process_.exitStatus(); }

  private:
    EngineStack(EventQueue& queue, Generation generation, EngineStackOptions options);

    // Declaration order is the reverse of destruction order (see the top of this file).
    EventQueue&                              queue_;
    Generation                               generation_;
    std::deque<std::unique_ptr<RequestSink>> sinks_;
    GomocupProtocol                          protocol_;
    ProcessTransport                         process_;
    RawLogTransport                          rawLog_;
    GomocupEngine                            gomocup_;
    DeadlineEngine                           deadline_;
};

/// Copies the startup flags into stack options: protocol, program, args, working directory,
/// stderr and the deadline grace (empty keeps the DeadlineEngine default).
[[nodiscard]] EngineStackOptions engineStackOptions(const Config& config);

/// Sets `options.frames` from the profile's frames for the Gomocup protocol (EP-10); another
/// protocol reads lines one by one, so each frame there is reported as `file:line: frame '<name>'
/// needs the Gomocup protocol; ignored`. Returns those messages, or the build error of a frame
/// that does not compile; empty when all is well.
[[nodiscard]] std::vector<std::string> setExtensionFrames(const profile::Profile& profile,
                                                          EngineStackOptions&     options);

/// Returns a factory that opens a Gomocup EngineStack with `options` for each generation.
[[nodiscard]] EngineFactory gomocupFactory(EngineStackOptions options);

/// Opens an EngineLink over `transport` (owned by the returned link) using `options.protocol`
/// (Gomocup, GTP, or KataGomo). Intended for both ProcessTransport wiring and fake-transport tests.
[[nodiscard]] std::expected<std::unique_ptr<EngineLink>, std::string> openEngineLink(
    std::unique_ptr<Transport> transport, EventQueue& queue, Generation generation,
    EngineStackOptions options, std::function<std::optional<int>()> exitStatus = {});

/// Returns a factory that spawns ProcessTransport and opens the adapter selected by
/// `options.protocol` (gomocup, gtp, or katagomo) for each generation.
[[nodiscard]] EngineFactory engineFactory(EngineStackOptions options);

}  // namespace gomo::cli
