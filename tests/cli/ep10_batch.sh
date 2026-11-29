#!/usr/bin/env bash
# EP-10: runs gomo-cli headless over fake_gomocup with an extension file holding a doc line, a
# frame and a map, and checks that `help <command>` prints the command's doc and nothing is
# reported for the new heads.
# Usage: ep10_batch.sh <gomo-cli> <fake_gomocup>
set -euo pipefail

cli="$1" fake="$2"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

cat >"$work/t.ext" <<'EXT'
command vcn name=YXVCN args=int setup=position until=terminal|error
doc vcn VCN search, depth 2..4
parse note regex="^MESSAGE NOTE (.*)$" fields=text:string
map note message text=text
frame block open="^MESSAGE BLOCK$" close="^MESSAGE ENDBLOCK$"
EXT
printf 'help vcn\nhelp stop\n' >"$work/script.gomo"

status=0
timeout 60 "$cli" -e "$fake" --ext "$work/t.ext" --script "$work/script.gomo" \
  >"$work/out" 2>"$work/err" || status=$?
expected_out='vcn <int> -- VCN search, depth 2..4
stop -- stop the running search or command'
if [ "$status" -ne 0 ] || [ "$(cat "$work/out")" != "$expected_out" ] || [ -s "$work/err" ]; then
  echo "ep10_batch: exit $status" >&2
  echo "--- stdout" >&2; cat "$work/out" >&2
  echo "--- stderr" >&2; cat "$work/err" >&2
  exit 1
fi
echo "ep10_batch: OK"
