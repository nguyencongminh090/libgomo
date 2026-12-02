#include "wiring/engine_stack.hpp"

#include <utility>
#include <variant>

#include "gomo/gtp/gtp_engine.hpp"
#include "gomo/katagomo/katagomo_engine.hpp"
#include "gomo/profile/loader.hpp"
#include "wiring/gtp_protocol.hpp"
#include "wiring/katagomo_protocol.hpp"

namespace gomo::cli {

namespace {

// DeadlineEngine's timeout text (gomo/engine/deadline_engine.hpp class comment).
constexpr std::string_view kNoAnswer = "engine did not answer";

RequestEncoder gomocupEncoder(profile::OptionTable options) {
    return [options = std::move(options)](const SearchRequest& request) {
        return encodeGomocupRequest(request, options);
    };
}

// Generic EngineLink over an injected Transport for GTP, KataGomo, or Gomocup. Destruction order
// mirrors EngineStack: ~ProtocolStack closes rawLog_ first (joining the reader thread), then
// destroys deadline_, adapter_, rawLog_, transport_, protocol_, and finally sinks_.
template <typename Adapter, typename Proto> class ProtocolStack final : public EngineLink {
  public:
    // `extra` goes to the adapter after its encoder (GomocupEngine's frames).
    template <typename... Extra>
    ProtocolStack(std::unique_ptr<Transport> transport, EventQueue& queue, Generation generation,
                  parse::LineParser logParser, parse::LineParser adapterParser,
                  RequestEncoder encoder, DeadlineEngine::Options deadline,
                  std::function<std::optional<int>()> exitStatus, Extra&&... extra)
        : queue_(queue), generation_(generation), transport_(std::move(transport)),
          rawLog_(*transport_, queue_, generation_, std::move(logParser), std::move(exitStatus)),
          adapter_(rawLog_, std::move(adapterParser), std::move(encoder),
                   std::forward<Extra>(extra)...),
          deadline_(adapter_, deadline) {}

    ~ProtocolStack() override { rawLog_.close(); }
    ProtocolStack(const ProtocolStack&)            = delete;
    ProtocolStack& operator=(const ProtocolStack&) = delete;

    [[nodiscard]] std::expected<void, EngineError> open() { return adapter_.open(); }

    [[nodiscard]] EnginePort&             engine() override { return deadline_; }
    [[nodiscard]] CommandPort&            commands() override { return deadline_; }
    [[nodiscard]] const ProtocolCommands& protocol() const override { return protocol_; }

    [[nodiscard]] RequestSink& newSink(std::uint64_t requestId) override {
        sinks_.push_back(std::make_unique<RequestSink>(queue_, generation_, requestId));
        return *sinks_.back();
    }

    [[nodiscard]] bool isNoAnswer(const SearchEvent& event) const override {
        const auto* error = std::get_if<ErrorEvent>(&event);
        return error && error->message == kNoAnswer;
    }

  private:
    EventQueue&                              queue_;
    Generation                               generation_;
    std::deque<std::unique_ptr<RequestSink>> sinks_;
    Proto                                    protocol_;
    std::unique_ptr<Transport>               transport_;
    RawLogTransport                          rawLog_;
    Adapter                                  adapter_;
    DeadlineEngine                           deadline_;
};

}  // namespace

EngineStack::EngineStack(EventQueue& queue, Generation generation, EngineStackOptions options)
    : queue_(queue), generation_(generation), process_(std::move(options.process)),
      rawLog_(process_, queue_, generation_, gomocupLineParser(options.extraParser),
              [this] { return process_.exitStatus(); }),
      gomocup_(rawLog_, gomocupLineParser(std::move(options.extraParser)),
               options.requestEncoder ? std::move(options.requestEncoder)
                                      : gomocupEncoder(options.profileOptions),
               std::move(options.frames), std::move(options.blocks), options.capabilities,
               options.profileOptions, std::move(options.fatalError)),
      deadline_(gomocup_, options.deadline) {}

std::expected<std::unique_ptr<EngineStack>, std::string> EngineStack::open(
    EventQueue& queue, Generation generation, EngineStackOptions options) {
    const std::string            program = options.process.program;
    std::unique_ptr<EngineStack> stack(new EngineStack(queue, generation, std::move(options)));
    if (!stack->gomocup_.open()) return std::unexpected("could not start engine: " + program);
    return stack;
}

EngineStack::~EngineStack() {
    // Before any member dies: afterwards no reader thread calls into the decorator, adapter or
    // sinks, so DeadlineEngine may be destroyed (its header's rule).
    rawLog_.close();
}

RequestSink& EngineStack::newSink(std::uint64_t requestId) {
    sinks_.push_back(std::make_unique<RequestSink>(queue_, generation_, requestId));
    return *sinks_.back();
}

bool EngineStack::isNoAnswer(const SearchEvent& event) const {
    const auto* error = std::get_if<ErrorEvent>(&event);
    return error && error->message == kNoAnswer;
}

std::vector<std::string> setExtensionFrames(const profile::Profile& profile,
                                            EngineStackOptions&     options) {
    std::vector<std::string> errors;
    // Frames are assembled by GomocupEngine only (EP-09).
    if (options.protocol == Protocol::Gomocup) {
        if (auto frames = gomocupExtensionFrames(profile)) {
            options.frames = std::move(*frames);
        } else {
            errors.push_back(std::move(frames.error()));
        }
        return errors;
    }
    for (const profile::FrameDef& frame : profile.frames) {
        errors.push_back(profile::LoadError{
            frame.source, "frame '" + frame.name + "' needs the Gomocup protocol; ignored"}
                             .message());
    }
    return errors;
}

EngineStackOptions engineStackOptions(const Config& config) {
    EngineStackOptions options;
    options.protocol                 = config.protocol;
    options.process.program          = config.program;
    options.process.args             = config.args;
    options.process.workingDirectory = config.workingDirectory;
    options.process.mergeStderr      = config.mergeStderr;
    if (config.grace) options.deadline.grace = *config.grace;
    return options;
}

EngineFactory gomocupFactory(EngineStackOptions options) {
    return [options = std::move(options)](
               EventQueue& queue,
               Generation  generation) -> std::expected<std::unique_ptr<EngineLink>, std::string> {
        auto stack = EngineStack::open(queue, generation, options);
        if (!stack) return std::unexpected(std::move(stack.error()));
        return std::unique_ptr<EngineLink>(std::move(*stack));
    };
}

std::expected<std::unique_ptr<EngineLink>, std::string> openEngineLink(
    std::unique_ptr<Transport> transport, EventQueue& queue, Generation generation,
    EngineStackOptions options, std::function<std::optional<int>()> exitStatus) {
    if (!transport) return std::unexpected("could not start engine: null transport");
    const std::string program = options.process.program;
    switch (options.protocol) {
    case Protocol::Gomocup: {
        auto encoder = options.requestEncoder ? std::move(options.requestEncoder)
                                              : gomocupEncoder(options.profileOptions);
        auto stack   = std::make_unique<ProtocolStack<GomocupEngine, GomocupProtocol>>(
            std::move(transport), queue, generation, gomocupLineParser(options.extraParser),
            gomocupLineParser(std::move(options.extraParser)), std::move(encoder), options.deadline,
            std::move(exitStatus), std::move(options.frames), std::move(options.blocks),
            options.capabilities, std::move(options.profileOptions), std::move(options.fatalError));
        if (!stack->open()) return std::unexpected("could not start engine: " + program);
        return std::unique_ptr<EngineLink>(std::move(stack));
    }
    case Protocol::Gtp: {
        auto stack = std::make_unique<ProtocolStack<GtpEngine, GtpProtocol>>(
            std::move(transport), queue, generation, gtpLogParser(options.extraParser),
            std::move(options.extraParser), RequestEncoder{}, options.deadline,
            std::move(exitStatus));
        if (!stack->open()) return std::unexpected("could not start engine: " + program);
        return std::unique_ptr<EngineLink>(std::move(stack));
    }
    case Protocol::KataGomo: {
        auto stack = std::make_unique<ProtocolStack<KataGomoEngine, KataGomoProtocol>>(
            std::move(transport), queue, generation, katagomoLineParser(options.extraParser),
            katagomoLineParser(std::move(options.extraParser)), RequestEncoder{}, options.deadline,
            std::move(exitStatus));
        if (!stack->open()) return std::unexpected("could not start engine: " + program);
        return std::unique_ptr<EngineLink>(std::move(stack));
    }
    }
    return std::unexpected("unsupported protocol");
}

EngineFactory engineFactory(EngineStackOptions options) {
    if (options.protocol == Protocol::Gomocup) return gomocupFactory(std::move(options));
    return [options = std::move(options)](
               EventQueue& queue,
               Generation  generation) -> std::expected<std::unique_ptr<EngineLink>, std::string> {
        auto  process = std::make_unique<ProcessTransport>(options.process);
        auto* raw     = process.get();
        return openEngineLink(std::move(process), queue, generation, options,
                              [raw] { return raw->exitStatus(); });
    };
}

}  // namespace gomo::cli
