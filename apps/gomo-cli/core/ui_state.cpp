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

namespace {

constexpr bool isUtf8Continuation(char c) noexcept {
    return (static_cast<unsigned char>(c) & 0xC0U) == 0x80U;
}

std::size_t prevUtf8Boundary(std::string_view text, std::size_t pos) noexcept {
    if (pos == 0) return 0;
    --pos;
    while (pos > 0 && isUtf8Continuation(text[pos])) --pos;
    return pos;
}

std::size_t nextUtf8Boundary(std::string_view text, std::size_t pos) noexcept {
    if (pos >= text.size()) return text.size();
    ++pos;
    while (pos < text.size() && isUtf8Continuation(text[pos])) ++pos;
    return pos;
}

}  // namespace

CommandLine::CommandLine(std::size_t historyLimit)
    : limit_(std::max<std::size_t>(historyLimit, 1)) {}

void CommandLine::insert(std::string_view typed) {
    text_.insert(cursor_, typed);
    cursor_ += typed.size();
    error_.reset();
    candidates_.clear();
}

bool CommandLine::erase() {
    if (cursor_ == 0) return false;
    const std::size_t cut = prevUtf8Boundary(text_, cursor_);
    text_.erase(cut, cursor_ - cut);
    cursor_ = cut;
    error_.reset();
    candidates_.clear();
    return true;
}

bool CommandLine::eraseForward() {
    if (cursor_ >= text_.size()) return false;
    const std::size_t end = nextUtf8Boundary(text_, cursor_);
    text_.erase(cursor_, end - cursor_);
    error_.reset();
    candidates_.clear();
    return true;
}

bool CommandLine::eraseWord() {
    if (cursor_ == 0) return false;
    std::size_t cut = cursor_;
    while (cut > 0 && text_[cut - 1] == ' ') --cut;
    while (cut > 0 && text_[cut - 1] != ' ') --cut;
    text_.erase(cut, cursor_ - cut);
    cursor_ = cut;
    error_.reset();
    candidates_.clear();
    return true;
}

bool CommandLine::clearLine() {
    if (text_.empty()) return false;
    text_.clear();
    cursor_ = 0;
    error_.reset();
    candidates_.clear();
    return true;
}

bool CommandLine::moveLeft() {
    if (cursor_ == 0) return false;
    cursor_ = prevUtf8Boundary(text_, cursor_);
    return true;
}

bool CommandLine::moveRight() {
    if (cursor_ >= text_.size()) return false;
    cursor_ = nextUtf8Boundary(text_, cursor_);
    return true;
}

bool CommandLine::moveHome() {
    if (cursor_ == 0) return false;
    cursor_ = 0;
    return true;
}

bool CommandLine::moveEnd() {
    if (cursor_ == text_.size()) return false;
    cursor_ = text_.size();
    return true;
}

void CommandLine::clear() {
    text_.clear();
    cursor_ = 0;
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
    text_   = history_[browse_];
    cursor_ = text_.size();
    error_.reset();
    candidates_.clear();
    return true;
}

bool CommandLine::next() {
    if (browse_ >= history_.size()) return false;
    ++browse_;
    text_   = browse_ == history_.size() ? draft_ : history_[browse_];
    cursor_ = text_.size();
    error_.reset();
    candidates_.clear();
    return true;
}

std::vector<std::string> CommandLine::complete(std::span<const std::string> extra) {
    const std::string_view before(text_.data(), cursor_);
    const std::size_t      firstSpace = before.find(' ');

    std::size_t              wordStart = 0;
    std::vector<std::string> matches;
    if (firstSpace == std::string_view::npos) {
        matches = completeCommandName(before, extra);
    } else {
        // Split words strictly before the current partial token.
        const std::size_t lastSpace    = before.rfind(' ');
        wordStart                      = lastSpace + 1;
        const std::string_view partial = before.substr(wordStart);

        std::vector<std::string_view> words;
        std::size_t                   pos = 0;
        while (pos < wordStart) {
            const std::size_t start = before.find_first_not_of(' ', pos);
            if (start == std::string_view::npos || start >= wordStart) break;
            const std::size_t end = before.find(' ', start);
            const std::size_t len = (end == std::string_view::npos || end > wordStart)
                                        ? wordStart - start
                                        : end - start;
            words.push_back(before.substr(start, len));
            pos = start + len;
        }
        if (words.empty()) return {};
        const std::string_view            command = words.front();
        std::span<const std::string_view> prior(words.data() + 1, words.size() - 1);
        matches = completeArgument(command, prior, partial, extra);
    }

    error_.reset();
    candidates_.clear();
    const std::size_t prefixLen = cursor_ - wordStart;
    if (matches.size() == 1) {
        const bool  addSpace    = cursor_ == text_.size() || text_[cursor_] != ' ';
        std::string replacement = matches.front() + (addSpace ? " " : "");
        text_.replace(wordStart, prefixLen, replacement);
        cursor_ = wordStart + replacement.size();
    } else if (matches.size() > 1) {
        // Sorted, so the common prefix of all is that of the first and the last.
        const std::string& first = matches.front();
        const std::string& last  = matches.back();
        std::size_t        same  = 0;
        while (same < first.size() && same < last.size() && first[same] == last[same]) ++same;
        if (same > prefixLen) {
            text_.replace(wordStart, prefixLen, first.substr(0, same));
            cursor_ = wordStart + same;
        }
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
