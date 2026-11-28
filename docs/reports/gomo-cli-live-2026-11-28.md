# gomo-cli live run against Rapfi V2 and V3 (2026-11-28)

Evidence for CLI-08 (features `CLI-08-live`): the analysis panel, `stop`, `analyze` (YXANALZ) with
a multi-PV table, a rejected cell, no valid cell, and V3's missing YXANALZ. Not kept code; the
excerpts are screen text with the ANSI codes stripped.

## Setup
- Build: `cmake --preset default && cmake --build --preset default` (Debug).
- V2: `../../Lab/Rapfi_V2/rapfi/Rapfi/build/pbrain-rapfi` (Rapfi 0.44.01, from the repo root).
- V3: `../../Lab/Rapfi_V3_PTR/dev/rapfi/gomoku-portal-ui-distribute/pbrain-rapfi` (0.43.02).
- Driven with `script` and timed keys, 170x40, `--time 3000`. No tmux. V2 run:

```
( sleep 2; printf ':raw YXSHOWINFO\r'; sleep 0.5; printf ':play h8\r'; sleep 0.3;
  printf ':play i9\r'; sleep 0.3; printf ':play i8\r'; sleep 0.5;
  printf ':go time=3000\r'; sleep 4; printf ':go time=0\r'; sleep 2; printf 's'; sleep 1.5;
  printf ':analyze g8 j8 h10\r'; sleep 4.5; printf 'a'; sleep 0.5; printf '\033[B'; sleep 0.5;
  printf '\033[B'; sleep 1; printf '\t'; sleep 0.5; printf ':analyze h8 g8 j8\r'; sleep 4.5;
  printf ':analyze h8 i9\r'; sleep 2; printf ':analyze p16\r'; sleep 1; printf ':quit\r';
  sleep 1 ) | script -qec "stty cols 170 rows 40; build/default/apps/gomo-cli/gomo-cli \
  --time 3000 --engine ../../Lab/Rapfi_V2/rapfi/Rapfi/build/pbrain-rapfi" /dev/null > out
sed -e 's/\x1b\[[0-9;?]*[a-zA-Z]//g' -e 's/\x1b[()][A-Z0-9]//g' -e 's/\r//g' out > out.txt
```

- `:raw YXSHOWINFO` first: Rapfi's default message mode is brief (only the closing `Speed` and
  `Bestline` lines); YXSHOWINFO switches it to normal, which prints a `Depth` line per depth and
  one `(n)` line per PV (see the fixture header of `tests/fixtures/gomocup/rapfi-nbest-normal.txt`).
  The app does not send it by itself. On an empty board Rapfi answers at once from its book, so
  three stones are played first.
- After each run `pgrep -x pbrain-rapfi` printed nothing; `:quit` exited 0 both times.

## Results (V2)
- Search updates live: the summary row during `go time=3000`, three frames apart, then the end.
  nodes and nps appear only with Rapfi's closing `Speed` line, the only line with a node count:

```
depth 14  nodes -  nps -  time 0.09s  score -100
best  j8 h10 i7 h9 h7 j7 g10 g8 k9 f8 e8 h6 h11
depth 17  nodes -  nps -  time 0.99s  score -170
best  g8 h7 h9 j9 g6 k8 i10 k10 l11 j8 l8 j11 j7 k9 k11 l9 f7 e6 m8 i7 h6 k6 k7 j6
depth 19  nodes 1.12M  nps 377K  time 2.97s  score -102
<< MESSAGE Speed 376K | Depth 19-44 | Eval -102 | Node 1119K | Time 2971ms
```

  nps is nodes / elapsed (1119K / 2.971 s); Rapfi's own `Speed` agrees.
- `stop` (`s`) ends `go time=0`: status `searching` -> `stopping` -> `idle`, console tail:

```
<< MESSAGE Depth 21-25 | Eval -152 | Time 1326ms | H9 J9 J8 K10 H7 K9 K7 J7 M9 I10 L8 N10 J6
>> YXSTOP
<< MESSAGE Depth 21-38 | Eval -129 | Time 1993ms | H9
<< MESSAGE Speed 722K | Depth 21-38 | Eval -129 | Node 1439K | Time 1993ms
```

- `analyze g8 j8 h10` sends exactly `YXANALZ`, `6,7`, `9,7`, `7,5`, `DONE` and answers with a
  three-row table (h10 is a lost cell: Rapfi's `-M26` is a MatedIn score). Move `<< 6,7`:

```
depth 20  nodes 2.28M  nps 856K  time 2.66s  score -133
best  g8 h7 g6 g7 h9 f7 e7 j9 i7 k8 j8 k7 k9 l10 h10 k10 l11 m10 h6 g5 j10 l9 j7 m8
  # move  score visits    win   draw pv
  1 g8     -133      -      -      - g8 h7 g6 g7 h9 f7 e7 j9 i7 k8 j8 k7 k9 l10 h10 k10 l11 m
  2 j8     -146      -      -      - j8 g9 i7 h10 h7 f8 e7 g8 e8 g7 g10 e6 h6 g5 g6 f7 d5 f5
  3 h10    -M26      -      -      - h10 j8 k8 i7 k6 j6 g9 j9 j7 g6 k10 h6 k9 k7 k11 k12 h4 i
```

- PV preview: `a` focuses the panel, two Down keys select row 2 and the board draws j8's line
  (`1` on j8, `2` g9, `3` i7, `4` h10) instead of the best line (`1` on g8); `*` is the last
  search's best move. Tab back to the board restores the best line.

```
best line (row 2 not selected)                   row 2 selected
 9  .  .  .  .  .  .  .  5  O  8 13 22  .  .  .   9  .  .  .  .  . 19  2 20  O  . 25  .  .  .  .
 8  .  .  .  .  .  .  1  X [X]11 10  . 24  .  .   8  .  .  .  .  9  6  8  X [X] 1  .  .  .  .  .
 7  .  .  .  .  7  6  4  *  9 23 12  .  .  .  .   7  .  .  . 24  7 16 10  *  3  .  .  .  .  .  .
  2 j8     -146 ...                               > 2 j8     -146 ...
```

- A rejected cell: `analyze h8 g8 j8` with h8 occupied. The occupied cell is sent (`7,7`, `6,7`,
  `9,7`); Rapfi prints `ERROR Coord is not valid or empty.`, the analysis keeps running and
  answers on the two valid cells:

```
engine Rapfi 0.44.01: analyzing | 15x15 freestyle | white to move | ERROR Coord is not valid or empty.
depth 22  nodes 2.57M  nps 866K  time 2.97s  score -208
  1 g8     -208      -      -      - g8 h7 h9 j9 g6 k8 j8 k7 k6 g7 i7 h6 f8 k10 l11 l9 i10 j1
> 2 j8     -225      -      -      - j8 g9 h10 g11 i7 h6 h7 j7 g10 f10 h11 f9 h12 h13 f8 k6 l
<< 6,7
```

- No valid cell: `analyze h8 i9` (both occupied) ends at once, no search:

```
<< ERROR Coord is not valid or empty.
<< ERROR Coord is not valid or empty.
<< ERROR No valid analyze move
engine Rapfi 0.44.01: idle | 15x15 freestyle | white to move | ERROR No valid analyze move
(analysis panel) no valid analyze move
```

- Off the board: `analyze p16` is refused with nothing sent: status `p16 is off the board`.

## Results (V3)
`( sleep 2; printf ':play h8\r'; sleep 0.3; printf ':analyze g8 j8\r'; sleep 2; printf ':quit\r';
sleep 1 )` against V3 (no YXSHOWINFO: in GUI mode V3 prints nothing for an unknown command).
The first reply ends the request; the list lines and DONE come back as unknown commands after it
and change nothing:

```
>> YXANALZ
>> 6,7
>> 9,7
>> DONE
<< OK
<< ERROR Unknown command: YXANALZ
<< ERROR Unknown command: 6,7
<< ERROR Unknown command: 9,7
<< ERROR Unknown command: DONE
engine Rapfi 0.43.02: idle | 15x15 freestyle | white to move | YXANALZ unsupported by the engine
(analysis panel) YXANALZ unsupported
```

## Not covered
V3 after YXSHOWINFO (silent on unknown commands: the analysis then waits until `stop`, which
cancels and nudges with ABOUT); Renju forbidden-point rejections; visits, winrate and drawrate
columns (Rapfi's alpha-beta search prints none; the MCTS build's `(W .., D ..)` lines feed them).
