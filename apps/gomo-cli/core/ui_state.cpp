#include "core/ui_state.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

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

std::optional<std::size_t> stepRow(std::optional<std::size_t> selected, int delta,
                                   std::size_t rows) noexcept {
    if (rows == 0 || (!selected && delta == 0)) return std::nullopt;
    const auto last = static_cast<long long>(rows) - 1;
    long long  at   = 0;
    if (selected) {
        at = std::min(static_cast<long long>(*selected), last) + delta;
    } else {
        at = delta < 0 ? last : 0;
    }
    return static_cast<std::size_t>(std::clamp(at, 0LL, last));
}

CommandLine::CommandLine(std::size_t historyLimit)
    : limit_(std::max<std::size_t>(historyLimit, 1)) {}

void CommandLine::insert(std::string_view typed) {
    text_ += typed;
    error_.reset();
    candidates_.clear();
}

bool CommandLine::erase() {
    if (text_.empty()) return false;
    // Drop UTF-8 continuation bytes with their lead byte, so a code point goes in one press.
    std::size_t cut = text_.size() - 1;
    while (cut > 0 && (static_cast<unsigned char>(text_[cut]) & 0xC0U) == 0x80U) --cut;
    text_.erase(cut);
    error_.reset();
    candidates_.clear();
    return true;
}

void CommandLine::clear() {
    text_.clear();
    draft_.clear();
    browse_ = history_.size();
    error_.reset();
    candidates_.clear();
}

bool CommandLine::previous() {
    if (browse_ == 0 || history_.empty()) return false;
    if (browse_ >= history_.size()) {
        draft_  = text_;
        browse_ = history_.size();
    }
    --browse_;
    text_ = history_[browse_];
    error_.reset();
    candidates_.clear();
    return true;
}

bool CommandLine::next() {
    if (browse_ >= history_.size()) return false;
    ++browse_;
    text_ = browse_ == history_.size() ? draft_ : history_[browse_];
    error_.reset();
    candidates_.clear();
    return true;
}

std::vector<std::string> CommandLine::complete(std::span<const std::string> extra) {
    if (text_.find(' ') != std::string::npos) return {};
    auto matches = completeCommandName(text_, extra);
    error_.reset();
    candidates_.clear();
    if (matches.size() == 1) {
        text_ = matches.front() + " ";
    } else if (matches.size() > 1) {
        // Sorted, so the common prefix of all is that of the first and the last.
        const std::string& first = matches.front();
        const std::string& last  = matches.back();
        std::size_t        same  = 0;
        while (same < first.size() && same < last.size() && first[same] == last[same]) ++same;
        if (same > text_.size()) text_ = first.substr(0, same);
        candidates_ = matches;
    }
    return matches;
}

std::expected<Action, ParseError> CommandLine::submit(std::span<const std::string> extensions) {
    auto parsed = parseCommand(text_, extensions);
    if (!parsed) {
        error_ = parsed.error();
        return parsed;
    }
    if (history_.empty() || history_.back() != text_) history_.push_back(text_);
    if (history_.size() > limit_) history_.erase(history_.begin());
    clear();
    return parsed;
}

}  // namespace gomo::cli
