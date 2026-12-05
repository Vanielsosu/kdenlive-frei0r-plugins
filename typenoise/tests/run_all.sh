#!/usr/bin/env bash
# run_all.sh — full test suite for the typenoise MLT producer.
set -e

cd "$(dirname "$0")/.."

make -s
python3 tests/test_xml.py
python3 tests/test_pack.py
bash tests/render_audio_test.sh

echo "ALL TESTS PASSED (1/1 artifact)"
