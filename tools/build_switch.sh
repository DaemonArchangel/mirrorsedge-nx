#!/usr/bin/env bash
# mirrorsedge-nx: Linux form of tools/build_switch.bat (deko3d only, Renut's Katamari hooks unregistered).
#   bash tools/build_switch.sh [jobs]            -> app/out/switch/renut.nro
#   NVK_SDK=<mesa-sdk> bash tools/build_switch.sh   links NVK (the emulated GPU can then run: banjo_renderer = "emulated")
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
BUILD_DIR="${BUILD_DIR:-$ROOT/app/out/switch}"
NVK_ARGS=(-DREXGLUE_SWITCH_NVK=OFF -DREXGLUE_SWITCH_NVK_SDK=)
if [ -n "${NVK_SDK:-}" ]; then
  NVK_SDK="$(realpath "$NVK_SDK")"
  test -s "$NVK_SDK/lib/libvulkan.a"
  NVK_ARGS=(-DREXGLUE_SWITCH_NVK=ON "-DREXGLUE_SWITCH_NVK_SDK=$NVK_SDK")
fi
# Reconfigure every time so changing NVK_SDK never silently uses an old cache.

  cmake -S "$ROOT/app" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    "-DCMAKE_TOOLCHAIN_FILE=$ROOT/tools/switch/cmake/switch-devkitA64.cmake" "-DREXSDK_DIR=$ROOT/sdk" \
    -DPython3_EXECUTABLE=/usr/bin/python3 -DPYTHON_EXECUTABLE=/usr/bin/python3 -DKATAMARI_RENUT_HOOKS=OFF \
    -DBANJO_DEKO3D_SPIRV_CROSS=/usr/bin/spirv-cross "-DBANJO_DEKO3D_UAM=$ROOT/out/deko3d_tools/uam-build/uam" \
    -DBANJO_GLSLANG_VALIDATOR=/usr/bin/glslangValidator "${NVK_ARGS[@]}" ${CMAKE_EXTRA:-}
cmake --build "$BUILD_DIR" -j "${1:-10}"
