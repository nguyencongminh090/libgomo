#include "gomo/parse/shape_parser.hpp"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace gomo::parse {

LineParser compileShapes(grammar::ShapeSet shapes) {
    // One immutable set shared by every copy of the parser; ShapeSet::match keeps no state.
    std::shared_ptr<const grammar::ShapeSet> set =
        std::make_shared<const grammar::ShapeSet>(std::move(shapes));
    return [set](std::string_view line) { return set->parse(line); };
}

grammar::LineShape parserShape(std::string name, LineParser parser) {
    if (!parser) return grammar::customShape(std::move(name), {});
    return grammar::customShape(
        std::move(name),
        [parser = std::move(parser)](std::string_view line) -> std::optional<SearchEvent> {
            SearchEvent event = parser(line);
            if (std::holds_alternative<UnparsedEvent>(event)) return std::nullopt;
            return event;
        });
}

}  // namespace gomo::parse
