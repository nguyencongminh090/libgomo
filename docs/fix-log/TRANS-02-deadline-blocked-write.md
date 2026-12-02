# TRANS-02-01 deadline-blocked-write (2026-12-02, owner claude)

## Symptom
With a child that does not read stdin and a request too big for the pipe (a 256x256 board, or
one 2 MiB line), `DeadlineEngine` delivered no terminal event after turnTime + grace. Found by
the 2026-12-02 repository review (`docs/reports/repo-quality-2026-12-02.md`, finding 2).

## Root cause
The watchdog called the wrapped `stop()` on its own thread. `GomocupEngine::stop()` takes
`writeMutex_`, which the blocked `startSearch` holds for the whole script, so the watchdog sat
in `stop()` and never reached its second grace or the timeout error. Closing the transport freed
the write, which is why the review saw the search end only after a close.

## Fix
`DeadlineEngine` runs the deadline's `inner_.stop()` on a second long-lived thread (`stopper`),
so the watchdog goes on to the timeout error. The engine stays Busy until the child answers or
the transport closes (AUD-03). The destructor joins the stopper, so it waits for a blocked write:
close the transport first (header doc). `GomocupEngine::stop()` and its locking are unchanged.
A late `YXSTOP` can reach a newer search only if the old one ended and a new one began while
the stopper still waited for the write lock; not guarded.

## Regression check
`trans02_full_pipe` (two cases in `tests/process/trans02_deadline_test.cpp`): a 2 MiB line and
the default encoder on a 256x256 board against `sleep 5`; the terminal ErrorEvent must arrive
within 3 s with turnTime and grace of 50 ms. Both fail without the fix.
