// Adapter from line shapes (core) to the LineParser seam of the adapters (parse layer, ADR-02).
#pragma once

#include <string>

#include "gomo/core/line_shape.hpp"
#include "gomo/parse/line_parser.hpp"

namespace gomo::parse {

/// A LineParser that answers `shapes.parse(line)`. The set is moved into one immutable shared
/// copy, so the parser and its copies may run on several reader threads at once. A line no
/// shape matches gives UnparsedEvent, so chainParsers falls through to its fallback.
[[nodiscard]] LineParser compileShapes(grammar::ShapeSet shapes);

/// A custom shape that runs `parser` and treats an UnparsedEvent answer as no match, so an
/// existing parser can take a tier. An empty `parser` gives a shape that checkShape rejects.
[[nodiscard]] grammar::LineShape parserShape(std::string name, LineParser parser);

}  // namespace gomo::parse
