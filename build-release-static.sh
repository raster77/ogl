#!/usr/bin/env bash
# Release build on Linux, static libraries: engine/engine-audio and their deps are linked into each
# executable. Output: build-release-static/examples/<name>/<name>
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")"

if ! command -v g++ >/dev/null 2>&1; then
    echo "[error] g++ not found. Install a toolchain, e.g.: sudo pacman -S base-devel cmake ninja" >&2
    exit 1
fi

GENERATOR=()
if command -v ninja >/dev/null 2>&1; then
    GENERATOR=(-G Ninja)
fi

fail() {
    echo
    echo "[error] Static release build failed" >&2
    exit 1
}

cmake -S . -B build-release-static "${GENERATOR[@]}" \
    -DCMAKE_BUILD_TYPE=Release \
    -DGL2D_BUILD_SHARED=OFF \
    -DCMAKE_C_COMPILER=gcc \
    -DCMAKE_CXX_COMPILER=g++ || fail

cmake --build build-release-static --parallel "$(nproc)" || fail

echo
echo "[ok] Static release build in build-release-static"
