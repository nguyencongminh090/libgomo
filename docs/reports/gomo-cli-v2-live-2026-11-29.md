# gomo-cli v2 live verification against Rapfi V2 (2026-11-29)

Evidence for `CLI-26` (feature `CLI-26-live`): verifies `gomo-cli` v2 interactive TUI (Unicode
board, ABOUT identification, `?` help overlay, dedicated key-hints footer, clean quit) and
headless `--batch --json` mode against live Rapfi V2 (`pbrain-rapfi`).

## Setup
- Build: `cmake --preset default && cmake --build --preset default` (Debug, warnings as errors).
- Engine: `../../Lab/Rapfi_V2/rapfi/Rapfi/build/pbrain-rapfi` (Rapfi 0.44.01).

## 1. Headless batch mode (`--batch --json`)
Command:
```sh
printf 'play h8\ngo time=500\nplay best\nquit\n' | \
  build/default/apps/gomo-cli/gomo-cli -e ../../Lab/Rapfi_V2/rapfi/Rapfi/build/pbrain-rapfi --batch --json
```

Observed output (exit status 0):
```json
{"type":"ok","command":"play h8"}
{"type":"bestmove","move":"h10","depth":"17","score":"-129"}
{"type":"ok","command":"play best"}
{"type":"ok","command":"quit"}
```

## 2. Interactive TUI (`script`, 170x40)
Command:
```sh
( sleep 2; printf ':raw ABOUT\r'; sleep 1; printf '?'; sleep 1; printf 'q'; sleep 1; printf ':quit\r' ) | \
  script -qec "stty cols 170 rows 40; build/default/apps/gomo-cli/gomo-cli -e ../../Lab/Rapfi_V2/rapfi/Rapfi/build/pbrain-rapfi" /dev/null > /tmp/gomo-cli-v2-out.txt
```

Observed stripped screen excerpts:
- Unicode board panel header: `Board 15x15, black (●) to move`
- Status bar with engine identification & state: `engine Rapfi 0.44.01: idle`
- Help overlay opened on `?` and closed on `q` without quitting: `Keybindings`
- Dedicated footer line: `m/c panels`
- Teardown: `:quit` exited 0; `pgrep -x pbrain-rapfi` reported no orphan process.
