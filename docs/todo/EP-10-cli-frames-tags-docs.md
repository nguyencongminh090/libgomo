---
id: EP-10-cli-frames-tags-docs
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-30
supersedes: []
links: [ADR-05-engine-profile, EP-08-engine-profile-design, EP-07-frames-doc-standard-tags, EP-09-gomocup-profile-frames]
planning: engine-profile
---
# gomo-cli: profile frames, doc text, standard tags, docs

## Scope
Split from EP-07 (2026-11-30). gomo-cli builds the Gomocup frames from `--ext` files (other
protocols: a load message, as the terminal-shape drop), shows a command's `doc` text in
`help <command>`, and renders `gomo.cell` (board), `gomo.status` and `gomo.progress`; README
and developer guide sections on the profile syntax.

## Don't
Change the EP-06 goldens; a standard tag is not shown twice (custom rows list other tags).

## Traps
`customs_` keeps the latest event per tag; `gomo.cell` needs one entry per cell and
`gomo.status` one per key. Labels and values are engine text: escape them (CLI-13).

Since EP-07, gomo-cli's loader already accepts `frame`, `map` and `doc` lines (they were "unknown
definition" before): `map` works through userShapes, `frame` loads but is not wired, `doc` is not
shown, and the unknown-head hint "(command, parse, rule, layout)" is stale. Declare the change as
an explicit intended-difference row (as ep06 does) without editing the pinned goldens.

## Done-when
Features in `docs/features.json` with `"todo": "EP-10"`, written when the todo starts.

## Evidence

## Links
`docs/design/engine-profile.md`, `apps/gomo-cli/README.md`, `docs/guide/developer-guide.tex`
