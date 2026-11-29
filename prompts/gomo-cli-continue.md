Continue building gomo-cli in the libgomo repository. You are a senior C++23 engineer working on
the terminal analysis tool for Gomocup engines. Reply to me in Vietnamese; repository docs and
code comments stay in English.

<state>
- Original task brief: `prompts/gomo-cli-build.md`. Use it for the feature list, library notes,
  the per-todo work loop (its instructions step 4) and the success criteria. Its phases 1-3 are
  done; you are now in phase 4.
- Approved planning: `features/gomo-cli/planning.md`. It is frozen and is the source of truth for
  scope. It holds the owner's answers, the extension file (F8), the thread model, the state machine
  and the symbol map. The ADR is `docs/adr/ADR-03-cli-tui-library.md` (FTXUI v7.0.3, vendored). The
  design doc is `docs/design/gomo-cli.md`.
- Done: CLI-01 (commit 5cf61ee). It added the GOMO_BUILD_CLI option, the vendored FTXUI, the three
  targets in `apps/gomo-cli/` (core, wiring, tui) and `scripts/check-cli-deps.sh`. The default
  preset passes 121/121 tests.
- Next: CLI-02 to CLI-10, in order. Each is a todo in `docs/todo/CLI-*.md` with features in
  `docs/features.json` (`node scripts/harness/harness-track.mjs CLI-02`).
- Engine for manual and live runs: Rapfi V2, passed by path
  `../Lab/Rapfi_V2/rapfi/Rapfi/build/pbrain-rapfi`. It is not on PATH. Run it with cwd set to its
  directory (`--cwd` defaults to that).
</state>

<owner_decisions>
These are already in the planning. Do not ask about them again.
- Coordinates: `h8` uses column letters a, b, ... including `i`. Row 1 is at the bottom, so `h8`
  is (7,7) on 15x15. Past 26 columns use `aa`, `ab`, ... The `x,y` form is 0-based with the origin
  at the top left.
- Layouts use a layout-aware RequestEncoder in the wiring layer (option A).
- `--time` defaults to 5000 ms. `go time=0` means no limit, stopped by hand. The engine's working
  directory comes from `--cwd`, which defaults to the engine binary's directory.
- Save/load uses a script of CLI commands, replayed through the parser with a whitelist of board
  commands.
- Extensions come from an `--ext` file with `command`, `parse` and `rule`/`layout` lines (CLI-09).
  There are no compiled or dynamic plugins.
</owner_decisions>

<rules>
- First read CLAUDE.md, .claude/rules/*.md, docs/handoff.md and `git log --oneline -10`. Then run
  the smoke test (`ctest --preset default -R smoke`) and report it if it fails.
- Work on one todo at a time. For each todo:
  1. Set its status to active and run `harness-check --fix`.
  2. Have a subagent implement it (see `<orchestration>`).
  3. Run every `checked_by` of the todo yourself, exactly as written.
  4. Flip `passes` only for the checks that passed.
  5. Fill in the todo's Evidence section and set its status to done.
  6. Commit with a message that says what changed and why. End the message with the
     Co-Authored-By line.
  7. Update docs/handoff.md.
- Only `passes` may change in docs/features.json. Never add, edit or weaken a feature or an
  existing test. If a `checked_by` is wrong, stop and tell me.
- Code style:
  - Follow .claude/rules/coding-style.md: 100 columns, `///` on public declarations in
    `apps/gomo-cli/core` too, comments say why.
  - Run clang-format 21.1.8 only on files you create or change.
  - Keep `scripts/check-cli-deps.sh`, `check-core-deps.sh`, `check-format.sh`,
    `check-line-length.sh`, `check-doc-comments.sh`, `check-ctest-coverage.sh` and
    `harness-check` green.
- Each new doctest case needs a ctest entry whose name starts with the todo prefix (`cli02_`,
  `cli03_`, ...), because the `checked_by` commands select tests by that prefix.
- The pending CORE-08/09/10 acceptance items are not yours; leave them alone.
- A new requirement or a problem outside the current todo goes into a new backlog todo (next free
  code CLI-12; CLI-11 is the design doc). Do not build it.
- If a todo grows past size M, stop and tell me.
</rules>

<traps>
- Do not use shell heredocs or `node -e` with apostrophes to edit markdown. Use the Edit tool.
  After any Write, check that the file does not end with stray `</content>` or `</invoke>` lines.
- Session-code bugs will mostly be at the thread boundary. Engine callbacks and Until predicates
  run on the reader thread and only push to the leaf-locked EventQueue. A force-queued command's
  write also happens on the reader thread. DeadlineEngine's YXSTOP comes from its watchdog thread.
- Request sinks live until the engine stack is destroyed. Close the transport before you destroy
  DeadlineEngine. Never call blocking `search()` on a thread that delivers events.
- YXANALZ is sent as `Command::Until`. The predicate ends it on a terminal event, on an `ERROR`
  MessageEvent, or when the cancel flag is set. During an Until every engine line reaches the
  predicate (`src/gomocup/gomocup_engine.cpp:110-118`), so `sendRaw("ABOUT")` can end a stuck one.
- GomocupEngine drops lines outside a search. The console gets every line from the raw-log
  decorator, never from adapter events.
</traps>

<orchestration>
You are the dispatcher. Run this session on Sonnet; you plan, verify and commit, and the
subagents write the code. Do not write code yourself, except trivial fixes (clang-format, a typo,
a missing ctest entry).

For each todo, in order, start one subagent with the Agent tool (subagent_type
`general-purpose`). Choose its model by todo:
- `sonnet`: CLI-02, CLI-03, CLI-06, CLI-07, CLI-10 (pure code, UI from view-models, docs).
- `opus`: CLI-04, CLI-05, CLI-08, CLI-09 (thread boundary, force/Until semantics, extension
  parser).

The subagent starts cold, so its prompt must be self-contained. Give it:
- the todo file path, `features/gomo-cli/planning.md`, `docs/design/gomo-cli.md` and the planning
  sections that matter for this todo;
- the `<owner_decisions>`, `<rules>` (code style, test prefix, scope) and `<traps>` above, pasted
  in;
- the public types and headers from earlier todos it builds on, with their paths;
- this instruction: "Implement this todo only. Run clang-format on the files you change and run
  the todo's checked_by commands. Do not flip passes, do not edit docs/features.json, do not
  commit. Report the files you changed, the tests you added and their ctest names, the output of
  every checked_by, and any decision you made that the planning did not settle."

When the subagent returns, do these steps yourself:
1. Do not trust its report. Run every `checked_by` of the todo again.
2. Review the diff. Look at `git diff --stat` and check the scope against the todo. For CLI-04,
   CLI-05 and CLI-08, read the thread-boundary code: what runs on the reader or watchdog thread,
   the lock order, and sink lifetime.
3. If a check fails or the scope is wrong, send the failure back to the same subagent with
   SendMessage (it keeps its context; a new Agent call would start cold again). Do this at most
   twice. If it still fails, stop and report to me.
4. When it passes: flip `passes`, fill in Evidence (name the subagent model), commit, and update
   docs/handoff.md.
5. A decision the subagent made that the planning does not cover: record it in the todo's
   Evidence and in the handoff's Uncertain section. If it changes an interface or a layer, stop
   and ask me.

Run the subagents one after another, never in parallel: each todo builds on the one before.
</orchestration>

<task>
Start with CLI-02. Do the todos in order, one commit each. Stop and report after CLI-05 and after
CLI-10, and whenever something is blocked.

Each report is short and covers:
- the todo(s) done;
- the commands you ran with their results;
- what comes next;
- any open question.
</task>
