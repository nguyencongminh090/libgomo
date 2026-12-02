# TRANS-01-01 close-callback-deadlock (2026-12-02, owner claude)

## Symptom
`ProcessTransport::close()` on an outer transport hung when its `onClosed` callback closed a
second `ProcessTransport`. Found by the 2026-12-02 repository review
(`docs/reports/repo-quality-2026-12-02.md`, finding 1). The destructors hung as well.

## Root cause
`close()` joined the reader thread while holding a function-local `static std::mutex`, shared by
every `ProcessTransport`. The outer reader thread runs `onClosed` -> `inner.close()`, which
takes the same static mutex that the outer `close()` caller holds while waiting for that reader.
Each side waits for the other. The mutex only needs to serialize callers of one instance.

## Fix
`joinMutex_` is now a member (`include/gomo/process/process_transport.hpp`), used in
`src/process/process_transport.cpp`. The `Transport` interface is unchanged.

## Regression check
`trans01_close_callback` in `tests/process/process_transport_test.cpp` (ctest entry
`trans01_close_callback`): two transports on `sleep 1`, the outer `onClosed` closes the inner.
Hung before the fix (killed by hand), passes in 0.8 s after. The close helper thread lets a
deadlock fail the check instead of blocking ctest.
