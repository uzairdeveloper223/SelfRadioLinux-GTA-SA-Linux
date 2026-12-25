#!/usr/bin/env bash
# Builds and runs the Linux host tests (strings, config, keys, ID3, FFT,
# DSP, library, favorites) against the real plugin sources.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${TMPDIR:-/tmp}/selfradio-sa-host-tests"
CXX="${CXX:-g++}"
mkdir -p "$OUT"

"$CXX" -std=c++17 -O1 -g -Wall -Wextra -DSR_DEFAULT_INI="\"$ROOT/SelfRadioSA.ini\"" -o "$OUT/host_tests" \
    "$ROOT/tests/host_tests.cpp" \
    "$ROOT/src/platform_posix.cpp" \
    "$ROOT/src/strings.cpp" \
    "$ROOT/src/config.cpp" \
    "$ROOT/src/keys.cpp" \
    "$ROOT/src/id3.cpp" \
    "$ROOT/src/spectrum.cpp" \
    "$ROOT/src/dsp.cpp" \
    "$ROOT/src/library.cpp"

"$OUT/host_tests" "$OUT/data"
