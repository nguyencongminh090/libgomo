#include "core/ui_state.hpp"

#include <algorithm>
#include <cstddef>

namespace gomo::cli {

Panel nextPanel(Panel current, int step, std::span<const Panel> order) {
    if (order.empty()) return current;
    const auto found = std::ranges::find(order, current);
    if (found == order.end()) return order.front();
    const int size  = static_cast<int>(order.size());
    const int index = static_cast<int>(found - order.begin());
    const int next  = ((index + step) % size + size) % size;
    return order[static_cast<std::size_t>(next)];
}

BoardCursor::BoardCursor(int width, int height)
    : width_(std::max(width, 1)), height_(std::max(height, 1)), at_{width_ / 2, height_ / 2} {}

void BoardCursor::move(int dx, int dy) {
    at_.x = std::clamp(at_.x + dx, 0, width_ - 1);
    at_.y = std::clamp(at_.y + dy, 0, height_ - 1);
}

void BoardCursor::resize(int width, int height) {
    width_  = std::max(width, 1);
    height_ = std::max(height, 1);
    move(0, 0);
}

Action BoardCursor::play() const {
    return Play{CoordSpec{.form = CoordSpec::Form::Xy, .column = at_.x, .row = at_.y}};
}

int stepSelection(int selected, int delta, int plies) noexcept {
    return std::clamp(selected + delta, 0, std::max(plies, 0));
}

}  // namespace gomo::cli
