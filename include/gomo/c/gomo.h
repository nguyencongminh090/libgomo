// Handle-based JSON C API for libgomo (ADR-12).
// All structured arguments and results are UTF-8 JSON documents carrying `schemaVersion`.
// Single-threaded per handle: call every function on one handle from the same thread.
#ifndef GOMO_C_GOMO_H
#define GOMO_C_GOMO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// Opaque handle to one protocol engine, its profile, pump transport and deadline state.
typedef struct gomo_engine gomo_engine;

/// Receives one UTF-8 JSON SearchEvent document during gomo_feed_line or gomo_tick.
/// `event_json` is valid only for the duration of this callback; copy it if needed later.
typedef void (*gomo_event_cb)(const char* event_json, void* user_data);

/// Receives one outgoing protocol command unit (a single line, or a multi-line block whose lines
/// are joined by '\n' with no trailing newline, ADR-07). Return 0 on success or non-zero to
/// report a transport write failure. `unit` is valid only for the duration of this callback.
typedef int (*gomo_write_cb)(const char* unit, void* user_data);

/// Returns the JSON schema version produced and accepted by this build (ADR-12).
int gomo_schema_version(void);

/// Creates a Gomocup engine handle configured from `profile_text` (NULL or empty uses adapter
/// defaults with no profile extensions). Returns NULL on invalid profile text; call
/// gomo_last_error() for the ApiResult JSON describing the failure. Free the handle with
/// gomo_destroy().
gomo_engine* gomo_create(const char* profile_text);

/// Returns the ApiResult JSON from the most recent failed gomo_create() on the calling thread, or
/// NULL if the last gomo_create() succeeded (or none failed). Valid until the next gomo_create()
/// on the calling thread or gomo_free().
const char* gomo_last_error(void);

/// Closes the handle's transport, cancels pending timers and frees all resources owned by `engine`.
/// Safe to call with NULL. Does not invoke the registered event sink during teardown.
void gomo_destroy(gomo_engine* engine);

/// Registers the outgoing command writer callback (NULL restores pull mode for
/// gomo_poll_command()). Returns an ApiResult JSON string valid until the next call on `engine`
/// or gomo_free().
const char* gomo_set_writer(gomo_engine* engine, gomo_write_cb callback, void* user_data);

/// Pops the next queued outgoing command unit (lines of a block joined by '\n') when no writer
/// callback is registered, or returns NULL if the queue is empty or `engine` is NULL. Valid until
/// the next call on `engine` or gomo_free().
const char* gomo_poll_command(gomo_engine* engine);

/// Registers the push event callback invoked during gomo_feed_line() and gomo_tick() (NULL
/// restores pull mode so events queue for gomo_poll()). Returns an ApiResult JSON string valid
/// until the next call on `engine` or gomo_free().
const char* gomo_set_sink(gomo_engine* engine, gomo_event_cb callback, void* user_data);

/// Pops the next queued UTF-8 JSON SearchEvent document when no sink callback is registered, or
/// returns NULL if no event is waiting or `engine` is NULL. Valid until the next call on `engine`
/// or gomo_free().
const char* gomo_poll(gomo_engine* engine);

/// Sets game rules from a Rules JSON document; sends nothing to the engine. Returns an ApiResult
/// JSON string (`invalidHandle`, `invalidJson`, `busy`, `notReady`, `unsupported`, or `ok`) valid
/// until the next call on `engine` or gomo_free().
const char* gomo_set_rules(gomo_engine* engine, const char* rules_json);

/// Applies one or more engine options from an Options JSON document (`{"options":{...}}`).
/// Returns an ApiResult JSON string (`invalidHandle`, `invalidJson`, `busy`, `notReady`,
/// `unsupported`, `transportFailed`, or `ok`) valid until the next call on `engine` or
/// gomo_free().
const char* gomo_set_options(gomo_engine* engine, const char* options_json);

/// Accepts optional multiPv (default 1) and minSecondMoveDistance (default 0) in limits_json.
/// Returns invalidValue without writing for non-integers, multiPv < 1 or a negative distance.
/// Starts a search from `position_json` and `limits_json` (pass `"{}"` for no limits). Emits
/// encoded protocol units through the writer callback (or outgoing queue) and arms any turn-time
/// deadline. Returns an ApiResult JSON string valid until the next call on `engine` or
/// gomo_free().
const char* gomo_start_search(gomo_engine* engine, const char* position_json,
                              const char* limits_json);

/// Feeds one output line printed by the engine (without '\n'; a trailing '\r' is stripped) and
/// pumps events to the sink callback or poll queue (unless called re-entrantly inside a writer
/// callback, in which case the line is queued until the write returns). Returns an ApiResult JSON
/// string valid until the next call on `engine` or gomo_free().
const char* gomo_feed_line(gomo_engine* engine, const char* line);

/// Reports that the engine's output stream ended (EOF) and pumps the resulting close event.
/// Returns an ApiResult JSON string valid until the next call on `engine` or gomo_free().
const char* gomo_feed_closed(gomo_engine* engine);

/// Advances the handle's monotonic clock to `now_ms` (milliseconds from origin 0; earlier values
/// do not move the clock backwards), runs due deadline timers, and pumps any queued engine lines.
/// Call once with the current timestamp before starting a search if your clock origin is non-zero.
/// Returns an ApiResult JSON string valid until the next call on `engine` or gomo_free().
const char* gomo_tick(gomo_engine* engine, int64_t now_ms);

/// Requests the engine to stop the active search early. Returns an ApiResult JSON string with an
/// extra `"result"` field (`"sent"` or `"unsupported"` when `canStop` is false), valid until the
/// next call on `engine` or gomo_free().
const char* gomo_stop(gomo_engine* engine);

/// Writes one raw protocol line (no newlines) to the engine. Returns an ApiResult JSON string
/// valid until the next call on `engine` or gomo_free().
const char* gomo_send_raw(gomo_engine* engine, const char* line);

/// Returns a Capabilities JSON document for `engine`, or an `invalidHandle` ApiResult JSON when
/// `engine` is NULL. Valid until the next call on `engine` or gomo_free().
const char* gomo_capabilities(gomo_engine* engine);

/// Returns a JSON state document (`{"schemaVersion":1,"state":"ready|busy|desynced|closed"}`),
/// or an `invalidHandle` ApiResult JSON when `engine` is NULL. Valid until the next call on
/// `engine` or gomo_free().
const char* gomo_state(gomo_engine* engine);

/// Returns an EngineInfo JSON document learned from the engine's ABOUT reply, or NULL if no
/// identity has been received yet or `engine` is NULL. Valid until the next call on `engine` or
/// gomo_free().
const char* gomo_engine_info(gomo_engine* engine);

/// Releases a string returned by this API. Safe with NULL and with handle-owned or static error
/// strings; do not read `str` after calling gomo_free(str).
void gomo_free(const char* str);

#ifdef __cplusplus
}
#endif

#endif  // GOMO_C_GOMO_H
