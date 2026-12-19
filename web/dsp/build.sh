#!/usr/bin/env bash
# Builds web/public/anode.wasm (single synth, web/dsp/anode_wasm.cpp) and web/public/studio.wasm
# (Anode Studio: 3 engines sharing one table pool, web/dsp/studio_wasm.cpp) from src/dsp/.
# Standalone WebAssembly (no JS glue): the page fetches the bytes on the main thread and the
# AudioWorklet instantiates them. Single-threaded (no pthreads, no SharedArrayBuffer), so it
# runs on GitHub Pages without COOP/COEP headers.
#
#   web/dsp/build.sh            -> web/public/anode.wasm and web/public/studio.wasm
#   web/dsp/build.sh anode      -> only anode.wasm   (OUT=path for a custom output path)
#   web/dsp/build.sh studio     -> only studio.wasm  (OUT=path for a custom output path)
#   ANODE_FLUSH_DENORMALS=0 ...  -> without the subnormal flush (for comparison only)
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
WHAT="${1:-all}"
mkdir -p "$ROOT/web/public"

# anode.wasm, 96 MiB initial memory (a multiple of 64 KiB): 8 built-in tables (~42 MB), two user
# tables per oscillator when used (~21 MB), engine and FFT scratch.
# studio.wasm, 120 MiB: the same ONE pool of 8 tables (~42 MB) shared by 3 engines, plus room for
# a few user tables. Growth stays allowed as a safety net; the JS side re-wraps its Float32Array
# views whenever memory.buffer changes (web/dsp/bench-studio.mjs counts the memory.grow events).
MAXIMUM_MEMORY=$((256 * 1024 * 1024))

em++ --version | head -1

build() { # name source initial-MiB
    local name="$1" src="$2" mem=$(( $3 * 1024 * 1024 ))
    local out="${OUT:-$ROOT/web/public/$name.wasm}"
    em++ -std=c++17 -O3 -DNDEBUG -DANODE_FLUSH_DENORMALS=${ANODE_FLUSH_DENORMALS:-1} -fno-exceptions -fno-rtti \
        -Wall -Wextra -Wno-unused-parameter -Wno-unused-private-field \
        -I"$ROOT/src/dsp" \
        "$HERE/$src" \
        -sSTANDALONE_WASM=1 --no-entry \
        -sINITIAL_MEMORY=$mem \
        -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=$MAXIMUM_MEMORY \
        -sFILESYSTEM=0 \
        -o "$out"
    local bytes gz
    bytes=$(wc -c < "$out" | tr -d ' ')
    gz=$(gzip -9 -c "$out" | wc -c | tr -d ' ')
    echo "built $out: $bytes bytes, gzip -9: $gz bytes"
}

case "$WHAT" in
    anode)  build anode  anode_wasm.cpp  96 ;;
    studio) build studio studio_wasm.cpp 120 ;;
    all)    [ -z "${OUT:-}" ] || { echo "OUT needs a single target (anode or studio)"; exit 1; }
            build anode  anode_wasm.cpp  96
            build studio studio_wasm.cpp 120 ;;
    *)      echo "usage: build.sh [anode|studio|all]"; exit 1 ;;
esac
