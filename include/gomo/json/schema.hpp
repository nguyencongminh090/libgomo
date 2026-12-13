// Versioned JSON schema codecs for libgomo core types and API results (ADR-10, ADR-12).
// Pure, thread-free, I/O-free, exception-free.
#pragma once

#include <expected>
#include <map>
#include <string>
#include <string_view>

#include "gomo/core/capabilities.hpp"
#include "gomo/core/engine_info.hpp"
#include "gomo/core/engine_port.hpp"
#include "gomo/core/limits.hpp"
#include "gomo/core/position.hpp"
#include "gomo/core/rules.hpp"
#include "gomo/core/score.hpp"
#include "gomo/core/search_event.hpp"
#include "gomo/core/search_request.hpp"
#include "gomo/core/value.hpp"
#include "gomo/json/error.hpp"

namespace gomo::json {

/// Version stamped as `"schemaVersion"` on every top-level JSON document (ADR-12).
/// Bumped on any breaking schema change while the library is unreleased.
inline constexpr int kSchemaVersion = 1;

/// Machine-readable status code carried by ApiResult documents (ADR-12).
enum class ResultCode {
    Ok,               ///< Call succeeded.
    Unsupported,      ///< Engine cannot express the request (EngineError::Unsupported).
    Busy,             ///< A search or command is already running (EngineError::Busy).
    NotReady,         ///< Engine is not started, is desynced, or closed (EngineError::NotReady).
    TransportFailed,  ///< Writing to the engine failed (EngineError::TransportFailed).
    InvalidJson,      ///< Caller JSON failed syntax or schema validation.
    InvalidHandle,    ///< Null or unknown engine handle.
    InvalidProfile,   ///< Profile text failed to load or validate.
    InvalidValue,     ///< A search flag is outside its allowed domain.
};

/// Outcome document returned by JSON API calls (ADR-12).
struct ApiResult {
    bool        ok{true};              ///< True on success, false on error.
    ResultCode  code{ResultCode::Ok};  ///< Status code (`"ok"` on success).
    std::string message{};             ///< Optional detail; empty on plain success.

    /// Compares ok, code and message.
    bool operator==(const ApiResult&) const = default;
};

/// Maps an EngineError to the corresponding ResultCode.
[[nodiscard]] ResultCode resultCodeFor(EngineError error) noexcept;

/// Returns the JSON string representation of `state` (`ready|busy|desynced|closed`).
[[nodiscard]] std::string_view toString(EngineState state) noexcept;
/// Returns the JSON string representation of `result` (`sent|unsupported`).
[[nodiscard]] std::string_view toString(StopResult result) noexcept;
/// Returns the JSON string representation of `code`.
[[nodiscard]] std::string_view toString(ResultCode code) noexcept;

/// Encodes `event` as a UTF-8 JSON document carrying `schemaVersion` and `type`.
/// For `InfoEvent`, adds derived `blackView` helpers (`score` when `sideToMove` is set, and
/// candidate `winrate` when `winratePerspective` allows conversion, ADR-10 / ADR-12).
[[nodiscard]] std::string toJson(
    const SearchEvent& event, WinratePerspective winratePerspective = WinratePerspective::Unknown);
/// Encodes `rules` as a UTF-8 JSON document carrying `schemaVersion`.
[[nodiscard]] std::string toJson(const Rules& rules);
/// Encodes `position` (board dimensions, layout and moves) as JSON carrying `schemaVersion`.
[[nodiscard]] std::string toJson(const Position& position);
/// Encodes `limits` as a UTF-8 JSON document carrying `schemaVersion`.
[[nodiscard]] std::string toJson(const Limits& limits);
/// Encodes `capabilities` as a UTF-8 JSON document carrying `schemaVersion`.
[[nodiscard]] std::string toJson(const Capabilities& capabilities);
/// Encodes `info` as a UTF-8 JSON document carrying `schemaVersion`.
[[nodiscard]] std::string toJson(const EngineInfo& info);
/// Encodes `result` as a UTF-8 JSON document carrying `schemaVersion`.
[[nodiscard]] std::string toJson(const ApiResult& result);
/// Encodes a named option map as a UTF-8 JSON document carrying `schemaVersion`.
[[nodiscard]] std::string toJsonOptions(const std::map<std::string, Value>& options);

/// Decodes a SearchEvent JSON document. Validates `schemaVersion` if present and ignores unknown
/// optional fields (including derived `blackView` helpers).
[[nodiscard]] std::expected<SearchEvent, JsonError> readSearchEvent(std::string_view text);
/// Decodes a Rules JSON document and runs `validate(rules)`.
[[nodiscard]] std::expected<Rules, JsonError> readRules(std::string_view text);
/// Decodes a Position JSON document through `Position::create` and `Position::play`.
[[nodiscard]] std::expected<Position, JsonError> readPosition(std::string_view text);
/// Holds the limits and per-search flags from the second startSearch argument.
struct SearchLimits {
    Limits limits{};                  ///< Resource limits passed through the deadline engine.
    int    multiPv{1};                ///< Requested principal variation count.
    int    minSecondMoveDistance{0};  ///< Zero disables the distance constraint.

    /// Applies per-search flags to the adapter-built request.
    void applyFlags(SearchRequest& request) const {
        request.multiPv               = multiPv;
        request.minSecondMoveDistance = minSecondMoveDistance;
    }
};

/// Decodes the v1 startSearch limits object, including optional per-search flags.
[[nodiscard]] std::expected<SearchLimits, ApiResult> readSearchLimits(std::string_view text);

/// Decodes a Limits JSON document.
[[nodiscard]] std::expected<Limits, JsonError> readLimits(std::string_view text);
/// Decodes a Capabilities JSON document.
[[nodiscard]] std::expected<Capabilities, JsonError> readCapabilities(std::string_view text);
/// Decodes an EngineInfo JSON document.
[[nodiscard]] std::expected<EngineInfo, JsonError> readEngineInfo(std::string_view text);
/// Decodes an ApiResult JSON document.
[[nodiscard]] std::expected<ApiResult, JsonError> readApiResult(std::string_view text);
/// Decodes an options map document (`{"options": {...}}`), accepting both tagged and plain JSON
/// values.
[[nodiscard]] std::expected<std::map<std::string, Value>, JsonError> readOptions(
    std::string_view text);

}  // namespace gomo::json
