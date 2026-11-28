#include "wiring/engine_stack.hpp"

#include <utility>
#include <variant>

namespace gomo::cli {

namespace {

// DeadlineEngine's timeout text (gomo/engine/deadline_engine.hpp class comment).
constexpr std::string_view kNoAnswer = "engine did not answer";

}  // namespace

EngineStack::EngineStack(EventQueue& queue, Generation generation, EngineStackOptions options)
    : queue_(queue), generation_(generation), process_(std::move(options.process)),
      rawLog_(process_, queue_, generation_, gomocupLineParser(options.extraParser),
              [this] { return process_.exitStatus(); }),
      gomocup_(rawLog_, gomocupLineParser(std::move(options.extraParser)), encodeGomocupRequest),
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

EngineStackOptions engineStackOptions(const Config& config) {
    EngineStackOptions options;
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

}  // namespace gomo::cli
