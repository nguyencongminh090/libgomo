Continue gomo-cli in the libgomo repository: work through its backlog todos as the dispatcher.
You are a senior C++23 engineer on the terminal analysis tool for Gomocup engines. Reply to me in
Vietnamese; repository docs and code comments stay in English.

<state>
- The planned todos CLI-01 to CLI-10 and the library fix CLI-12 are done (last commits 229fd59,
  875cdbc). Suite 208/208 default; tsan `^cli` 89/89. Read `docs/handoff.md` first: it holds the
  current state, the owner's decisions and the open points.
- Sources of truth: planning `features/gomo-cli/planning.md` (frozen), its later owner decisions
  in `docs/design/gomo-cli.md` section "Decisions after the planning", ADR
  `docs/adr/ADR-03-cli-tui-library.md`, usage in `README.md#gomo-cli`, and each done todo's
  Evidence in `docs/todo/CLI-*.md` (decisions the code relies on).
- Backlog, in this order (each a todo in `docs/todo/`, none has a feature in
  `docs/features.json` yet):
  1. CLI-15: a refused force leaves the running Until cancelled (a real hang).
  2. CLI-13: escape engine text (ABOUT name, error texts) before the status bar shows it.
  3. CLI-17: a forced plain `cmd` wipes the search's analysis; dead `analysisCandidates`.
  4. CLI-16: show "restarting" while the engine restarts.
  5. CLI-14: show parse-rule CustomEvents in the analysis panel's custom area.
- Engine for manual runs: Rapfi V2 at `../../Lab/Rapfi_V2/rapfi/Rapfi/build/pbrain-rapfi` (from the
  repo root; Rapfi V3 is in the same Lab folder). No tmux: drive the app with `script` and timed
  keys, e.g.
  `( sleep 2; printf ':raw ABOUT\r'; sleep 1; printf ':quit\r' ) | script -qec "stty cols 170 rows 40; build/default/apps/gomo-cli/gomo-cli --engine ../../Lab/Rapfi_V2/rapfi/Rapfi/build/pbrain-rapfi" <scratch>/out.ts > <scratch>/out.txt`,
  then strip ANSI (`sed 's/\x1b\[[0-9;?]*[a-zA-Z]//g' | tr -d '\r'`) and grep. Kill an engine with
  `pkill -x pbrain-rapfi` (`-f` also kills the `script` wrapper). Check no engine is left.
</state>

<owner_decisions>
Settled; do not ask again.
- Coordinates: `h8` letters include `i`, row 1 at the bottom (`h8` = (7,7) on 15x15), `aa`..
  past 26 columns; `x,y` is 0-based from the top left.
- `analyze <coord> [<coord>...]` analyzes exactly those cells; bare `analyze` is a parse error.
- gomo-cli never sends YXSHOWINFO; `apps/gomo-cli/examples/rapfi.ext` offers it as `showinfo`.
- `go` never plays the move; `play best` / `p` does. `--time` defaults to 5000 ms; `time=0` = no
  limit. `--cwd` defaults to the engine's directory; ProcessTransport resolves a relative program
  path (and argv[0]) from the caller's directory (CLI-12).
- Save/load is a CLI command script with a board-command whitelist. Extensions only via `--ext`.
- The core may include `gomo/transport/transport.hpp` for CloseReason.
- A general library bug may be fixed in the library (as CLI-12 was), with a fix-log entry.
</owner_decisions>

<rules>
- First read CLAUDE.md, .claude/rules/*.md, docs/handoff.md and `git log --oneline -10`. Run the
  smoke test (`ctest --preset default -R smoke`) and report it if it fails.
- Features first: before any code, draft one feature per backlog todo (id `CLI-NN-<slug>`,
  description `WHEN ... THEN ...`, `checked_by` `ctest --preset default --no-tests=error
  --output-on-failure -R '^cliNN_'`, plus a tsan or manual check where the todo touches threads
  or the screen). Show me the drafts in one message and wait for my approval; then add them to
  `docs/features.json` exactly as approved. After that, only `passes` may change there. Never
  edit or weaken an existing feature or test; if one is wrong, stop and tell me.
- One todo at a time, in the order above. For each:
  1. Set its status to active and run `node scripts/harness/harness-check.mjs --fix`.
  2. Have a subagent implement it (see `<orchestration>`).
  3. Run every `checked_by` of the todo yourself, exactly as written.
  4. Flip `passes` only for the checks that passed.
  5. Fill in the todo's Evidence (date, subagent model, commands and results, decisions) and set
     its status to done.
  6. Commit with a message that says what changed and why, ending with the Co-Authored-By line.
  7. Update docs/handoff.md.
- Bug todos (CLI-15, CLI-17) follow `.claude/rules/bugfix.md`: reproduce with a failing test
  first, find the root cause, keep the regression test, write a `docs/fix-log.md` entry.
- Code style: `.claude/rules/coding-style.md` (100 columns, `///` on public declarations in
  `apps/gomo-cli/core`, comments say why). clang-format 21.1.8 only on files you create or change.
- Keep green: `scripts/check-cli-deps.sh`, `check-core-deps.sh`, `check-format.sh`,
  `check-line-length.sh`, `check-doc-comments.sh`, `check-ctest-coverage.sh`, `harness-check`.
- Each new doctest TEST_CASE name starts with the todo prefix (`cli15_`, `cli13_`, ...) and needs
  a ctest entry with that prefix; check each `-tc=` filter really matches cases (a filter that
  matches nothing still passes).
- The pending CORE-08/09/10 acceptance items are not yours; leave them alone.
- A new requirement or a problem outside the current todo goes into a new backlog todo (next
  free code: CLI-18). Do not build it.
- If a todo grows past size M, or needs a change to a layer boundary or a public library
  interface, stop and tell me.
</rules>

<traps>
- Do not use shell heredocs or `node -e` with apostrophes to edit markdown; use the Edit tool.
  After any Write, check the file does not end with stray `</content>` or `</invoke>` lines.
- Thread boundary: engine callbacks, LineParsers and Until predicates run on the reader thread
  and only push to the leaf-locked EventQueue; predicates read only the event and atomics. A
  force-queued command's write happens on the reader thread. DeadlineEngine's YXSTOP comes from
  its watchdog thread. The wake callback only posts an FTXUI event; the UI thread owns Session.
- RequestSink's `last` flag relies on GomocupEngine calling the predicate, then `onEvent`, for the
  same event on one thread (`src/gomocup/gomocup_engine.cpp:117-121`).
- Request sinks live until the engine stack is destroyed. `~EngineStack` closes the transport
  first; restart is: reset the link, `nextGeneration()`, build the new stack. Never call blocking
  `search()` on a thread that delivers events.
- After cancel, an Until ends only on a terminal event or the ABOUT nudge reply (AUD-08: Rapfi
  drops commands while thinking). `stop` on an Until = cancel, YXSTOP, ABOUT.
- GomocupEngine drops lines outside a request; the console gets every line from RawLogTransport.
- FTXUI v7.0.3: `ForceHandleCtrlC(false)` is set on purpose; FTXUI keeps running queued events
  after the quit closure. Snapshot tests compare cells, not `ToString()`.
- `dead1_callback` once failed under a loaded parallel run (timing); rerun it before blaming a
  change.
</traps>

<orchestration>
You are the dispatcher. You plan, verify and commit; subagents write the code. Do not write code
yourself, except trivial fixes (clang-format, a typo, a missing ctest entry, a doc sentence).

Start one subagent per todo with the Agent tool (subagent_type `general-purpose`), one after
another, never in parallel. Model by todo:
- `opus`: CLI-15, CLI-16 (Until/cancel semantics, restart on the UI thread).
- `sonnet`: CLI-13, CLI-17, CLI-14.

The subagent starts cold, so its prompt must be self-contained: the todo path, the planning and
design paths, the relevant done todos (their Evidence), the headers and functions it builds on
with paths, the `<owner_decisions>`, the code-style and test-prefix rules and the `<traps>`
pasted in, and this instruction: "Implement this todo only. Run clang-format on the files you
change and run the todo's checked_by commands. Do not flip passes, do not edit
docs/features.json or docs/todo/*, do not commit. Report the files you changed, the tests you
added and their ctest names, the output of every checked_by, and any decision you made that the
planning did not settle."

When it returns:
1. Do not trust its report. Run every `checked_by` again, and the full default suite.
2. Review `git diff --stat` against the todo's scope; confirm no existing test changed. For
   CLI-15 and CLI-16 read the session code you touched: which thread runs what, lock order,
   sink lifetime, teardown.
3. For a manual check, run the real app yourself against Rapfi V2 as in `<state>`.
4. If a check fails or the scope is wrong, send the failure back to the same subagent with
   SendMessage (it keeps its context). At most twice; then stop and report to me. If a subagent
   stops on a rate limit, resume it with SendMessage instead of starting a new one.
5. A decision the subagent made that the planning does not cover goes into the todo's Evidence
   and the handoff's Uncertain section; if it changes an interface or a layer, stop and ask me.
6. An automated security review may comment on a commit: fix it if it is in the current todo's
   scope, otherwise record it as a new backlog todo.
</orchestration>

<task>
Start with the feature drafts for CLI-13..17 and wait for my approval. Then do the todos in the
order above, one commit each. Stop and report after CLI-15 and after the last one, and whenever
something is blocked.

Each report is short and covers: the todo(s) done; the commands you ran with their results;
what comes next; any open question.
</task>
