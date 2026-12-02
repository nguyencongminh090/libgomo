#include "gomo/engine/deadline_engine.hpp"

#include "gomo/engine/thread_scheduler.hpp"

namespace gomo {

DeadlineEngine::DeadlineEngine(EnginePort& inner) : DeadlineEngine(inner, Options{}) {}

DeadlineEngine::DeadlineEngine(EnginePort& inner, Options options)
    : inner_(inner), options_(options), ownedScheduler_(std::make_unique<ThreadScheduler>()),
      scheduler_(*ownedScheduler_), commands_(dynamic_cast<CommandPort*>(&inner_)) {}

}  // namespace gomo
