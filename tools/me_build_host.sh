#!/usr/bin/env bash
# Linux host generator; no game data is needed for this stage.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${HOST_BUILD_DIR:-$ROOT/out/host}"
cmake -S "$ROOT/sdk" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    "-DCMAKE_C_COMPILER=${CC:-clang}" "-DCMAKE_CXX_COMPILER=${CXX:-clang++}" \
    -DREXGLUE_ENABLE_TRACY=OFF -DREXGLUE_BUILD_TESTS=OFF
cmake --build "$BUILD_DIR" --target rexglue --parallel "${JOBS:-2}"
