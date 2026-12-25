#!/usr/bin/env bash
# Builds the two game files of Self Radio for GTA San Andreas:
#   SelfRadioSA.cleo - 32-bit CLEO 4 plugin (PE DLL, placed in CLEO/)
#   SelfRadioSA.cs   - SCM ticker that calls the plugin's opcode 2C10 every frame
#
# Requirements:
#   - an i686 (32-bit) mingw-w64 cross compiler (llvm-mingw or gcc)
#   - a Java runtime (8+) for the CLEO SCM compiler
#   - the CLEO compiler checkout, by default at ../model/cleo-compiler
#     (override with COMPILER_DIR=/path/to/cleo-compiler)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
COMPILER_DIR="${COMPILER_DIR:-$ROOT/../model/cleo-compiler}"
JAVA="${JAVA:-java}"

find_mingw_bin() {
    if [ -n "${MINGW_BIN:-}" ] && [ -x "$MINGW_BIN/i686-w64-mingw32-g++" ]; then
        printf '%s\n' "$MINGW_BIN"
        return 0
    fi
    if command -v i686-w64-mingw32-g++ >/dev/null 2>&1; then
        dirname "$(command -v i686-w64-mingw32-g++)"
        return 0
    fi
    local d
    for d in "$HOME"/llvm-mingw*/bin /opt/llvm-mingw/bin /usr/local/llvm-mingw/bin \
             /opt/mingw32/bin /usr/bin; do
        if [ -x "$d/i686-w64-mingw32-g++" ]; then
            printf '%s\n' "$d"
            return 0
        fi
    done
    return 1
}

echo "==> Building SelfRadioSA.cleo"
if ! MINGW="$(find_mingw_bin)"; then
    echo "error: i686-w64-mingw32-g++ not found. Set MINGW_BIN to the bin directory of a 32-bit mingw-w64 toolchain." >&2
    exit 1
fi
CXX="$MINGW/i686-w64-mingw32-g++"

SRCS=(
    src/main.cpp
    src/radio.cpp
    src/ui_win.cpp
    src/platform_win.cpp
    src/strings.cpp
    src/id3.cpp
    src/spectrum.cpp
    src/dsp.cpp
    src/keys.cpp
    src/config.cpp
    src/library.cpp
    src/bass_api.cpp
    src/radio_player.cpp
)

"$CXX" -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter \
    -shared -o "$ROOT/SelfRadioSA.cleo" \
    "${SRCS[@]/#/$ROOT/}" \
    -static-libgcc -static-libstdc++
echo "    $(stat -c %s "$ROOT/SelfRadioSA.cleo") bytes"

echo "==> Building SelfRadioSA.cs"
if [ ! -d "$COMPILER_DIR/bin" ]; then
    echo "error: CLEO compiler not found at $COMPILER_DIR (set COMPILER_DIR)." >&2
    exit 1
fi
if ! command -v "$JAVA" >/dev/null 2>&1; then
    echo "error: java not found (needed for the CLEO SCM compiler)." >&2
    exit 1
fi
# opcodes.ini teaches the compiler the plugin's custom opcode 2C10; the stock
# SASCM.INI is still needed for the standard opcodes used by the ticker.
(
    cd "$COMPILER_DIR"
    "$JAVA" -cp bin Main compile "$ROOT/scripts/SelfRadioSA.txt" \
        --ini "res/SASCM.INI,$ROOT/scripts/opcodes.ini" \
        -o "$ROOT/SelfRadioSA.cs"
)
echo "    $(stat -c %s "$ROOT/SelfRadioSA.cs") bytes"
echo "Done. Copy SelfRadioSA.cleo, SelfRadioSA.cs and SelfRadioSA.ini into GTA-San-Andreas/CLEO/."
