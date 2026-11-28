#include "core/event_queue.hpp"

#include <utility>

namespace gomo::cli {

namespace {

template <class... Ts> struct Overloaded : Ts... {
    using Ts::operator()...;
};

}  // namespace

LineKind lineKind(const SearchEvent& event) noexcept {
    return std::visit(Overloaded{
                          [](const InfoEvent&) { return LineKind::Info; },
                          [](const BestMoveEvent&) { return LineKind::BestMove; },
                          [](const SwapEvent&) { return LineKind::BestMove; },
                          [](const PassEvent&) { return LineKind::BestMove; },
                          [](const ResignEvent&) { return LineKind::BestMove; },
                          [](const ErrorEvent&) { return LineKind::Error; },
                          [](const MessageEvent&) { return LineKind::Message; },
                          [](const UnparsedEvent&) { return LineKind::Unparsed; },
                          [](const CustomEvent&) { return LineKind::Custom; },
                      },
                      event);
}

Generation generationOf(const QueueItem& item) noexcept {
    return std::visit([](const auto& value) { return value.generation; }, item);
}

EventQueue::EventQueue(Wake wake) : wake_(std::move(wake)) {}

void EventQueue::push(QueueItem item) {
    bool wasEmpty = false;
    {
        std::scoped_lock lock(mutex_);
        wasEmpty = items_.empty();
        items_.push_back(std::move(item));
    }
    // Leaf lock: wake runs after the unlock, so a wake that pushes or drains cannot deadlock.
    if (wasEmpty && wake_) wake_();
}

std::vector<QueueItem> EventQueue::drain() {
    std::vector<QueueItem> taken;
    Generation             current{};
    {
        std::scoped_lock lock(mutex_);
        taken.swap(items_);
        current = generation_;
    }
    std::erase_if(taken,
                  [current](const QueueItem& item) { return generationOf(item) != current; });
    return taken;
}

Generation EventQueue::nextGeneration() {
    std::scoped_lock lock(mutex_);
    return ++generation_;
}

Generation EventQueue::generation() const {
    std::scoped_lock lock(mutex_);
    return generation_;
}

}  // namespace gomo::cli
