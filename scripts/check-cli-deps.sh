#!/usr/bin/env bash
# Proves the gomo-cli layer rules (planning gomo-cli, ADR-03). Exit 0 = clean, 1 = violation(s).
#
#  1. apps/gomo-cli/core and apps/gomo-cli/wiring include no FTXUI header: only the TUI sees it.
#  2. apps/gomo-cli/core includes no protocol adapter, process or TUI-wiring header: it depends
#     on the ports (EnginePort, CommandPort) only.
#  3. Nothing in the library (include/, src/, the top-level CMakeLists.txt outside its one
#     GOMO_BUILD_CLI switch) refers to apps/: the library never depends on the app.
#  4. apps/gomo-cli/tui (except main.cpp) includes no wiring/ header: only main.cpp wires the
#     engine stack to the TUI.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root"

status=0
for d in apps/gomo-cli/core apps/gomo-cli/wiring; do
  [ -d "$d" ] || { echo "missing directory: $d" >&2; exit 2; }
  if grep -rnE '#include[[:space:]]*[<"]ftxui/' "$d"; then status=1; fi
done
if grep -rnE '#include[[:space:]]*[<"](gomo/(gomocup|gtp|katagomo|process)/|wiring/|tui/)' \
     apps/gomo-cli/core; then
  status=1
fi
for f in apps/gomo-cli/tui/*.hpp apps/gomo-cli/tui/*.cpp; do
  [ -e "$f" ] || continue
  [ "$(basename "$f")" = "main.cpp" ] && continue
  if grep -nE '#include[[:space:]]*[<"]wiring/' "$f"; then status=1; fi
done
if grep -rnE 'apps/|gomo_cli|gomo-cli' include src; then status=1; fi
# The top-level CMakeLists may mention apps/ only in its add_subdirectory(apps/gomo-cli) line.
if grep -nE 'apps/|gomo_cli' CMakeLists.txt | grep -vE 'add_subdirectory\(apps/gomo-cli\)|^[0-9]+:#'; then
  status=1
fi

if [ "$status" -ne 0 ]; then
  echo "check-cli-deps: FAIL (see the layer rules at the top of this script)" >&2
else
  echo "check-cli-deps: OK"
fi
exit "$status"
