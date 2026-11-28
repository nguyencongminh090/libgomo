#include "core/console.hpp"

#include <algorithm>
#include <format>
#include <utility>
#include <variant>

#include "core/session.hpp"

namespace gomo::cli {

namespace {

// Control characters would move the terminal cursor or ring the bell; show them as `\xNN`.
std::string escaped(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 0x20U || byte == 0x7FU) {
            out += std::format("\\x{:02X}", static_cast<unsigned>(byte));
        } else {
            out += c;
        }
    }
    return out;
}

std::size_t index(ConsoleKind kind) noexcept { return static_cast<std::size_t>(kind); }

}  // namespace

ConsoleLog::ConsoleLog(std::size_t capacity) : capacity_(std::max<std::size_t>(capacity, 1)) {
    shown_.fill(true);
}

void ConsoleLog::append(const QueueItem& item) {
    if (const auto* raw = std::get_if<RawLine>(&item)) {
        const bool sent = raw->direction == LineDirection::Sent;
        add(sent ? ConsoleKind::Sent : consoleKind(raw->kind), sent ? ">> " : "<< ", raw->text);
    } else if (const auto* closed = std::get_if<Closed>(&item)) {
        add(ConsoleKind::Closed, "-- ",
            describe(SessionState::Closed{closed->reason, closed->exitStatus}));
    }
}

void ConsoleLog::add(ConsoleKind kind, std::string_view prefix, std::string_view text) {
    // CLI-04: a refused write is recorded as given, so it may hold `\n` or `\r\n`; each piece
    // becomes its own row. A trailing break adds no empty row.
    std::size_t start = 0;
    for (;;) {
        const std::size_t brk = text.find_first_of("\r\n", start);
        const auto part = text.substr(start, brk == std::string_view::npos ? brk : brk - start);
        rows_.push_back(Entry{next_++, ConsoleRow{kind, std::string{prefix} + escaped(part)}});
        if (rows_.size() > capacity_) rows_.pop_front();
        if (brk == std::string_view::npos) break;
        start = brk + 1;
        if (text[brk] == '\r' && start < text.size() && text[start] == '\n') ++start;
        if (start >= text.size()) break;
    }
}

void ConsoleLog::toggle(ConsoleKind kind) noexcept {
    shown_[index(kind)] = !shown_[index(kind)];
    scroll_             = std::min(scroll_, visibleCount() == 0 ? 0 : visibleCount() - 1);
}

bool ConsoleLog::shown(ConsoleKind kind) const noexcept { return shown_[index(kind)]; }

void ConsoleLog::setPaused(bool paused) noexcept {
    if (paused && !paused_) frozenEnd_ = next_;
    paused_ = paused;
    if (!paused) scroll_ = 0;
}

void ConsoleLog::scroll(int rows) {
    if (rows > 0) setPaused(true);
    if (!paused_) return;
    const std::size_t count = visibleCount();
    const auto        limit = static_cast<long long>(count == 0 ? 0 : count - 1);
    const long long   next  = std::clamp(static_cast<long long>(scroll_) + rows, 0LL, limit);
    scroll_                 = static_cast<std::size_t>(next);
}

std::size_t ConsoleLog::visibleCount() const noexcept {
    const std::uint64_t end = paused_ ? frozenEnd_ : next_;
    return static_cast<std::size_t>(std::ranges::count_if(rows_, [&](const Entry& entry) {
        return entry.seq < end && shown_[index(entry.row.kind)];
    }));
}

ConsoleView ConsoleLog::makeView(std::size_t maxRows) const {
    ConsoleView view;
    view.shown   = shown_;
    view.paused  = paused_;
    view.newRows = paused_ ? static_cast<std::size_t>(next_ - frozenEnd_) : 0;
    view.below   = scroll_;

    // Walk back from the newest row: skip rows after the freeze and the scrolled-over rows,
    // collect up to maxRows, then put them oldest first.
    const std::uint64_t end  = paused_ ? frozenEnd_ : next_;
    std::size_t         skip = scroll_;
    for (auto it = rows_.rbegin(); it != rows_.rend() && view.rows.size() < maxRows; ++it) {
        if (it->seq >= end || !shown_[index(it->row.kind)]) continue;
        if (skip > 0) {
            --skip;
            continue;
        }
        view.rows.push_back(it->row);
    }
    std::ranges::reverse(view.rows);
    return view;
}

}  // namespace gomo::cli
