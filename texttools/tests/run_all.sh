#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Run the full test harness for all three artifacts.
set -u -o pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

run_step() {
  # $1 step name, rest: command
  local name="$1"; shift
  if ! "$@"; then
    echo "FAIL: $name"
    exit 1
  fi
}

run_step "make_assets" bash tests/make_assets.sh
run_step "make" make -s
run_step "render_test_source" bash tests/render_test_source.sh
run_step "check_source_frames" python3 tests/check_source_frames.py
run_step "render_test_typing" bash tests/render_test_typing.sh
run_step "check_typing_frames" python3 tests/check_typing_frames.py
run_step "test_typing_sound" python3 tests/test_typing_sound.py
run_step "test_xml" python3 tests/test_xml.py

echo "Empty Source generator: PASS"
echo "Typing Text effect: PASS"
echo "Typing Sound tool: PASS"
echo "ALL TESTS PASSED (3/3 artifacts)"
