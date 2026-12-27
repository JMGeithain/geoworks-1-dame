#!/bin/sh
# Emulator-Tests: sh tests/test.sh [Zahl der Spiele]
# (wie build.sh, dazu die Python-Pakete unicorn und pillow)
set -eu
cd "$(dirname "$0")/.."
CDEFS=-dTEST sh build.sh
mkdir -p out/test; cp out/dame.com out/dame.map out/test/
sh build.sh                             # wieder das richtige Programm
python3 tests/run_tests.py out/test/dame.com out/test/dame.map out/test "$@"
