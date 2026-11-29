#!/usr/bin/env bash
# EP-06: runs gomo-cli headless with --ext files over fake_gomocup and compares its stdout, its
# stderr (the load messages, in order) and every line it wrote to the engine with goldens recorded
# from gomo-cli before it moved onto the library profile (tests/fixtures/ep06).
# Usage: ep06_batch.sh <gomo-cli> <fake_gomocup> <repo root> [--record]
set -euo pipefail

cli="$1" fake="$2" root="$3" mode="${4:-check}"
fixtures="$root/tests/fixtures/ep06"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

# The engine is a wrapper that logs its stdin, so the golden pins the wire bytes.
cat >"$work/engine" <<WRAP
#!/bin/sh
exec tee -a "$work/engine.log" | "$fake"
WRAP
chmod +x "$work/engine"

cd "$fixtures"
status=0
timeout 60 "$cli" -e "$work/engine" --ext "$root/apps/gomo-cli/examples/rapfi.ext" \
  --ext good.ext --ext bad.ext --ext missing.ext --script script.gomo \
  >"$work/out" 2>"$work/err" || status=$?
echo "exit $status" >>"$work/out"

for name in out err engine.log; do
  if [ "$mode" = "--record" ]; then
    cp "$work/$name" "$fixtures/expected.$name"
  elif ! diff -u "$fixtures/expected.$name" "$work/$name"; then
    echo "ep06_batch: $name differs from the golden" >&2
    exit 1
  fi
done
echo "ep06_batch: OK"
