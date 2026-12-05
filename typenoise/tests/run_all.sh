#!/usr/bin/env bash
# run_all.sh — full test suite for the typenoise MLT producer.
set -e

cd "$(dirname "$0")/.."

make -s
echo "== recorder engine unit tests =="
python3 -m unittest discover -s tests/recorder -p 'test_audio_engine.py' -v
python3 tests/test_xml.py
python3 tests/test_pack.py
bash tests/render_audio_test.sh

echo "ALL TESTS PASSED (1/1 artifact)"
