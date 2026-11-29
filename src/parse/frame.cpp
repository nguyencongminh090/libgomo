#include "gomo/parse/frame.hpp"

#include <cstddef>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gomo/core/search_event.hpp"

namespace gomo::parse {
namespace {

// Checks one line of `owner` (a kind or the terminals); `role` names the line in the error.
std::expected<void, std::string> checkLine(const std::string& owner, std::string_view role,
                                           const FrameLine& line) {
    if (line.name.empty()) {
        return std::unexpected(owner + ": the " + std::string{role} + " name is empty");
    }
    if (!line.test) {
        return std::unexpected(owner + ": the " + std::string{role} + " test is empty");
    }
    return {};
}

bool anyAccepts(const std::vector<FrameLine>& lines, std::string_view line) {
    for (const FrameLine& candidate : lines) {
        if (candidate.test(line)) return true;
    }
    return false;
}

}  // namespace

FrameLine codeLine(std::string name, LineTest test) {
    return FrameLine{std::move(name), std::move(test)};
}

std::expected<FrameLine, std::string> shapeLine(grammar::LineShape shape) {
    if (shape.custom) {
        return std::unexpected("shape '" + shape.name +
                               "': a custom shape cannot be a frame line; use codeLine");
    }
    // The mapper never runs; a placeholder lets checkShape validate the rest of the pattern.
    if (!shape.toEvent) {
        shape.toEvent = [](const grammar::ShapeMatch&) { return SearchEvent{UnparsedEvent{}}; };
    }
    if (auto checked = grammar::checkShape(shape); !checked) {
        return std::unexpected(std::move(checked.error()));
    }
    std::string name = shape.name;
    // Shared and immutable, so copies of the FrameLine (and of a Framer) stay cheap.
    std::shared_ptr<const grammar::LineShape> held =
        std::make_shared<const grammar::LineShape>(std::move(shape));
    return FrameLine{std::move(name), [held](std::string_view line) {
                         return grammar::matchShape(*held, line).has_value();
                     }};
}

std::expected<void, std::string> Framer::add(FrameKind added) {
    if (added.name.empty()) return std::unexpected(std::string{"frame kind: the name is empty"});
    const std::string owner = "frame kind '" + added.name + "'";
    for (const FrameKind& existing : kinds_) {
        if (existing.name == added.name) return std::unexpected(owner + ": the name is used");
    }
    if (auto checked = checkLine(owner, "open", added.open); !checked) return checked;
    if (auto checked = checkLine(owner, "close", added.close); !checked) return checked;
    for (const FrameLine& line : added.body) {
        if (auto checked = checkLine(owner, "body", line); !checked) return checked;
    }
    kinds_.push_back(std::move(added));
    return {};
}

std::expected<void, std::string> Framer::addTerminal(FrameLine line) {
    if (line.name.empty()) return std::unexpected(std::string{"terminal: the name is empty"});
    if (!line.test) { return std::unexpected("terminal '" + line.name + "': the test is empty"); }
    terminals_.push_back(std::move(line));
    return {};
}

FrameStep Framer::feed(std::string_view line) {
    if (!open_) {
        for (std::size_t i = 0; i < kinds_.size(); ++i) {
            if (!kinds_[i].open.test(line)) continue;
            // Terminals run only once an open test matched, so idle lines cost the opens alone.
            if (anyAccepts(terminals_, line)) return FrameStep{};
            open_ = Frame{i, std::string{line}, {}, std::nullopt};
            return FrameStep{FrameRole::Open, std::nullopt};
        }
        return FrameStep{};
    }
    // A terminal line ends the search, so it must never be swallowed by an open frame.
    if (anyAccepts(terminals_, line)) return FrameStep{FrameRole::Outside, reset()};
    const FrameKind& openKind = kinds_[open_->kind];
    if (openKind.close.test(line)) {
        open_->close = std::string{line};
        return FrameStep{FrameRole::Close, reset()};
    }
    if (anyAccepts(openKind.body, line)) {
        open_->body.emplace_back(line);
        return FrameStep{FrameRole::Body, std::nullopt};
    }
    return FrameStep{};
}

std::optional<Frame> Framer::reset() { return std::exchange(open_, std::nullopt); }

bool Framer::isOpen() const noexcept { return open_.has_value(); }

const Frame* Framer::current() const noexcept { return open_ ? &*open_ : nullptr; }

std::size_t Framer::kindCount() const noexcept { return kinds_.size(); }

const FrameKind* Framer::kind(std::size_t index) const noexcept {
    return index < kinds_.size() ? &kinds_[index] : nullptr;
}

}  // namespace gomo::parse
