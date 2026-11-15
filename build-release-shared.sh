#!/usr/bin/env bash
# Release build on Linux, shared libraries (GL2D_BUILD_SHARED=ON): libengine.so, libengine-audio.so,
# libglfw.so, libglad.so, libimgui.so. Every executable and shared library lands in
# build-release-shared/bin.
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
    echo "[error] Shared release build failed" >&2
    exit 1
}

cmake -S . -B build-release-shared "${GENERATOR[@]}" \
    -DCMAKE_BUILD_TYPE=Release \
    -DGL2D_BUILD_SHARED=ON \
    -DCMAKE_C_COMPILER=gcc \
    -DCMAKE_CXX_COMPILER=g++ || fail

cmake --build build-release-shared --parallel "$(nproc)" || fail

echo
echo "[ok] Shared release build in build-release-shared/bin"
