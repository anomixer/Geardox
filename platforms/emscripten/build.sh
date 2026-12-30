#!/usr/bin/env bash
# Build the Geardox libretro core for WebAssembly and link the test frontend.
#
#   ./build.sh            build core (if needed) and the page
#   ./build.sh --core     rebuild the core only
#   ./build.sh --clean    drop the core archive and start over
#
# Needs emsdk activated (source /path/to/emsdk/emsdk_env.sh) and GNU make.

set -euo pipefail

# Pick up emsdk from the usual spots when the caller did not activate it.
if ! command -v em++ >/dev/null 2>&1; then
    for candidate in "${EMSDK:-}" /c/dev/emsdk /c/emsdk "$HOME/emsdk"; do
        if [ -n "$candidate" ] && [ -f "$candidate/emsdk_env.sh" ]; then
            # shellcheck disable=SC1091
            source "$candidate/emsdk_env.sh" >/dev/null 2>&1 || true
            break
        fi
    done
fi

if ! command -v em++ >/dev/null 2>&1; then
    echo "em++ not found: activate emsdk first (source <emsdk>/emsdk_env.sh)" >&2
    exit 1
fi

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
CORE_DIR="$ROOT/platforms/libretro"
CORE_BC="$CORE_DIR/geardox_libretro_emscripten.bc"
DIST="$HERE/dist"

JOBS="${JOBS:-$(nproc 2>/dev/null || echo 4)}"

if [ "${1:-}" = "--clean" ]; then
    rm -f "$CORE_BC"
    rm -rf "$DIST"
    echo "cleaned"
    exit 0
fi

build_core() {
    echo "== core: make platform=emscripten =="
    make -C "$CORE_DIR" platform=emscripten CC=emcc CXX=em++ AR=emar -j"$JOBS"
}

if [ ! -f "$CORE_BC" ]; then
    build_core
elif [ "${1:-}" = "--core" ]; then
    build_core
fi

echo "== link: host + core =="
mkdir -p "$DIST"

# emar writes a plain ar archive, but the .bc suffix makes clang try to parse
# it as a single bitcode file. Hand it over as .a instead.
CORE_AR="$DIST/geardox_core.a"
cp "$CORE_BC" "$CORE_AR"

DEPS="$ROOT/platforms/shared/dependencies"
INCLUDES="-I$CORE_DIR -I$ROOT/src"
INCLUDES="$INCLUDES -I$DEPS/miniz -I$DEPS/mt32emu/src -I$DEPS/bochs_fpu -I$DEPS/seabios -I$DEPS/freedos"
INCLUDES="$INCLUDES -I$DEPS/doskey -I$DEPS/lzma/include -I$DEPS/libchdr/include -I$DEPS/zstd"
INCLUDES="$INCLUDES -I$DEPS/lightning/include -I$DEPS/fluidsynth/include -I$DEPS/json -I$DEPS/mINI"
INCLUDES="$INCLUDES -I$DEPS/stb -I$DEPS/minivorbis"

em++ \
    -O3 -fno-exceptions -fno-rtti \
    $INCLUDES \
    "$HERE/host_wasm.cpp" \
    "$CORE_AR" \
    -o "$DIST/index.html" \
    --shell-file "$HERE/shell.html" \
    -lidbfs.js \
    -sALLOW_MEMORY_GROWTH=1 \
    -sINITIAL_MEMORY=268435456 \
    -sSTACK_SIZE=1048576 \
    -sFORCE_FILESYSTEM=1 \
    -sEXPORT_NAME=Module \
    -sEXPORTED_FUNCTIONS='["_malloc","_free"]' \
    -sEXPORTED_RUNTIME_METHODS='["FS","IDBFS","UTF8ToString","ccall","cwrap","HEAPU8","HEAP16","HEAPU32"]' \
    -sASSERTIONS=0 \
    -sENVIRONMENT=web \
    -sALLOW_TABLE_GROWTH=0

echo "== copy: catalog data =="
mkdir -p "$DIST/catalog"
cp "$HERE/catalog/"*.js "$DIST/catalog/"

echo "== done =="
ls -lh "$DIST"
