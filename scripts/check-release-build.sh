#!/usr/bin/env bash
# Builds the `release` preset (Release, -O3, warnings as errors) so optimizer-only warnings fail a
# test run, not a later Release build (BUILD-01: g++ 15 reports false positives only after -O2
# inlining, which the Debug preset never sees).
# Usage: scripts/check-release-build.sh   Exit 0 = the Release tree builds with no warning.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root"

cmake --preset release >/dev/null
cmake --build --preset release
echo "check-release-build: OK"
