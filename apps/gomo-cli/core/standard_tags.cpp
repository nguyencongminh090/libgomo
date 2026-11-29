#include "core/standard_tags.hpp"

#include <algorithm>
#include <string_view>
#include <utility>

#include "gomo/profile/profile.hpp"

namespace gomo::cli {
namespace {

const Value* field(const CustomEvent& event, std::string_view name) {
    auto it = std::ranges::find(event.fields, name, &std::pair<std::string, Value>::first);
    return it == event.fields.end() ? nullptr : &it->second;
}

template <typename T> const T* fieldAs(const CustomEvent& event, std::string_view name) {
    const Value* value = field(event, name);
    return value ? std::get_if<T>(value) : nullptr;
}

}  // namespace

bool StandardReports::add(const CustomEvent& event) {
    namespace tags = profile::tags;
    if (event.tag == tags::cell) {
        const auto* coord = fieldAs<Coord>(event, "coord");
        if (!coord) return true;
        // Built whole and moved: copy-assigning a Value trips GCC 15 -O3 free-nonheap-object
        // (as BUILD-01).
        const auto*  label = fieldAs<std::string>(event, "label");
        const Value* value = field(event, "value");
        CellNote     note{*coord, label ? *label : std::string{},
                      value ? std::optional<Value>{std::in_place, *value} : std::nullopt};
        auto         kept = std::ranges::find(cells, *coord, &CellNote::coord);
        if (kept != cells.end()) {
            *kept = std::move(note);
        } else {
            cells.push_back(std::move(note));
        }
        return true;
    }
    if (event.tag == tags::status) {
        const auto*  key   = fieldAs<std::string>(event, "key");
        const Value* value = field(event, "value");
        if (!key || !value) return true;
        StatusField next{*key, *value};
        auto        kept = std::ranges::find(status, *key, &StatusField::key);
        if (kept != status.end()) {
            *kept = std::move(next);
        } else {
            status.push_back(std::move(next));
        }
        return true;
    }
    if (event.tag == tags::progress) {
        const auto* done = fieldAs<std::int64_t>(event, "done");
        if (!done) return true;
        Progress next{.done = *done, .total = {}, .text = {}};
        if (const auto* total = fieldAs<std::int64_t>(event, "total")) next.total = *total;
        if (const auto* text = fieldAs<std::string>(event, "text")) next.text = *text;
        progress = std::move(next);
        return true;
    }
    return std::string_view{event.tag}.starts_with(tags::reserved);
}

void StandardReports::clear() {
    cells.clear();
    status.clear();
    progress.reset();
}

bool StandardReports::empty() const noexcept {
    return cells.empty() && status.empty() && !progress;
}

}  // namespace gomo::cli
