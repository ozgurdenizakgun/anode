#!/usr/bin/env bash
# Builds web/public/anode.wasm from src/dsp/ + web/dsp/anode_wasm.cpp with Emscripten.
# Standalone WebAssembly (no JS glue): the page fetches the bytes on the main thread and the
# AudioWorklet instantiates them. Single-threaded (no pthreads, no SharedArrayBuffer), so it
# runs on GitHub Pages without COOP/COEP headers.
#
#   web/dsp/build.sh            -> web/public/anode.wasm
#   OUT=path web/dsp/build.sh   -> custom output path
#   ANODE_FLUSH_DENORMALS=0 ...  -> without the subnormal flush (for comparison only)
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
OUT="${OUT:-$ROOT/web/public/anode.wasm}"
mkdir -p "$(dirname "$OUT")"

# 96 MiB initial memory (a multiple of 64 KiB): 8 built-in tables (~42 MB), two user tables per
# oscillator when used (~21 MB), engine and FFT scratch. Growth stays allowed as a safety net;
# the JS side re-wraps its Float32Array views whenever memory.buffer changes.
INITIAL_MEMORY=$((96 * 1024 * 1024))
MAXIMUM_MEMORY=$((256 * 1024 * 1024))

em++ --version | head -1

em++ -std=c++17 -O3 -DNDEBUG -DANODE_FLUSH_DENORMALS=${ANODE_FLUSH_DENORMALS:-1} -fno-exceptions -fno-rtti \
    -Wall -Wextra -Wno-unused-parameter -Wno-unused-private-field \
    -I"$ROOT/src/dsp" \
    "$HERE/anode_wasm.cpp" \
    -sSTANDALONE_WASM=1 --no-entry \
    -sINITIAL_MEMORY=$INITIAL_MEMORY \
    -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=$MAXIMUM_MEMORY \
    -sFILESYSTEM=0 \
    -o "$OUT"

bytes=$(wc -c < "$OUT" | tr -d ' ')
gz=$(gzip -9 -c "$OUT" | wc -c | tr -d ' ')
echo "built $OUT: $bytes bytes, gzip -9: $gz bytes"
