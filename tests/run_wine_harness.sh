#!/usr/bin/env bash
# Optional integration tests that run under Wine with the game's own bass.dll:
#   1. tests/wine_harness.cpp - RadioPlayer decode/stream/seek/DSP checks against
#      generated MP3 and WAV files.
#   2. tests/load_plugin.cpp + tests/fake_cleo.cpp - loads SelfRadioSA.cleo with
#      and without a stand-in CLEO.asi and checks that opcode 2C10 is registered.
#
# Requirements: 32-bit mingw-w64, wine (win32 prefix), ffmpeg, and bass.dll
# from the game directory (GAME_DIR, default ../GTA-San-Andreas).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GAME_DIR="${GAME_DIR:-$ROOT/../GTA-San-Andreas}"
WORK="${WORK:-${TMPDIR:-/tmp}/selfradio-sa-wine-harness}"
MINGW="${MINGW_BIN:-}"
WINE="${WINE:-wine}"

if [ -z "$MINGW" ]; then
    if command -v i686-w64-mingw32-g++ >/dev/null 2>&1; then
        MINGW="$(dirname "$(command -v i686-w64-mingw32-g++)")"
    else
        for d in "$HOME"/llvm-mingw*/bin /opt/llvm-mingw/bin /usr/local/llvm-mingw/bin; do
            if [ -x "$d/i686-w64-mingw32-g++" ]; then MINGW="$d"; break; fi
        done
    fi
fi
[ -n "$MINGW" ] && [ -x "$MINGW/i686-w64-mingw32-g++" ] || { echo "error: i686-w64-mingw32-g++ not found (set MINGW_BIN)" >&2; exit 1; }
for tool in "$WINE" ffmpeg; do
    command -v "$tool" >/dev/null 2>&1 || { echo "error: $tool not found" >&2; exit 1; }
done
[ -f "$GAME_DIR/bass.dll" ] || { echo "error: bass.dll not found in $GAME_DIR (set GAME_DIR)" >&2; exit 1; }
[ -f "$ROOT/SelfRadioSA.cleo" ] || { echo "error: build SelfRadioSA.cleo first (./build.sh)" >&2; exit 1; }

CXX="$MINGW/i686-w64-mingw32-g++"
SRC="$ROOT/src"
rm -rf "$WORK"
mkdir -p "$WORK/media" "$WORK/plugin"
cp "$GAME_DIR/bass.dll" "$WORK/"
cp "$ROOT/SelfRadioSA.cleo" "$WORK/plugin/"

echo "==> Generating test audio"
# 0.5-amplitude sine first, then stereo upmix; mono.wav stays mono.
ffmpeg -loglevel error -y -f lavfi -i "sine=frequency=440:sample_rate=44100:duration=2" \
    -af "volume=4,aformat=channel_layouts=stereo" -c:a libmp3lame -b:a 192k "$WORK/media/tone2s.mp3"
ffmpeg -loglevel error -y -f lavfi -i "sine=frequency=880:sample_rate=22050:duration=1.5" \
    -af "volume=4" -c:a pcm_s16le "$WORK/media/mono.wav"

echo "==> Building harnesses"
"$CXX" -std=c++17 -O1 -Wall -Wextra -I"$SRC" -o "$WORK/harness.exe" "$ROOT/tests/wine_harness.cpp" \
    "$SRC/radio_player.cpp" "$SRC/dsp.cpp" "$SRC/spectrum.cpp" "$SRC/bass_api.cpp" "$SRC/platform_win.cpp" \
    -static-libgcc -static-libstdc++
# The .def pins the export names: real CLEO.asi 4.4.4 exports only the
# stdcall-decorated `_CLEO_RegisterOpcode@8`, with a leading underscore.
"$CXX" -shared -O1 -o "$WORK/CLEO.asi" "$ROOT/tests/fake_cleo.cpp" "$ROOT/tests/fake_cleo.def" \
    -static-libgcc -static-libstdc++
"$CXX" -O1 -o "$WORK/load.exe" "$ROOT/tests/load_plugin.cpp"

if [ -n "${WINE_PREFIX:-}" ]; then
    PREFIX="$WINE_PREFIX"
else
    PREFIX="$WORK/prefix"
    if [ ! -d "$PREFIX/drive_c" ]; then
        echo "==> Initialising a win32 Wine prefix in $PREFIX"
        WINEPREFIX="$PREFIX" WINEARCH=win32 WINEDEBUG=-all "$WINE" wineboot -u >/dev/null 2>&1 || true
    fi
fi

export WINEPREFIX="$PREFIX" WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml="

echo "==> Running RadioPlayer harness (BASS 2.4)"
(
    cd "$WORK"
    timeout 180 "$WINE" harness.exe > harness.log 2>&1 || { cat harness.log; echo "error: harness failed" >&2; exit 1; }
    grep -v '^  ok' harness.log || true
    grep -q ' 0 failed' harness.log
)

echo "==> Running plugin load / opcode registration check"
(
    cd "$WORK"
    timeout 60 "$WINE" load.exe > load.log 2>&1 || { cat load.log; echo "error: plugin load test failed" >&2; exit 1; }
    cat load.log
    grep -q 'registered opcode=0x2C10' load.log
)

echo "All Wine harness checks passed."
