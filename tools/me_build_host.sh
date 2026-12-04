#!/usr/bin/env bash
# Linux host generator; no game data is needed for this stage.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${HOST_BUILD_DIR:-$ROOT/out/host}"
# Match the SDK's linux-amd64 / linux-arm64 presets; do not use -march=native.
case "$(uname -m)" in
    x86_64) ARCH_FLAG=-march=x86-64-v2 ;;
    aarch64|arm64) ARCH_FLAG=-march=armv8-a ;;
    *) echo "Unsupported Linux host architecture: $(uname -m)" >&2; exit 1 ;;
esac
# Fail immediately when the host C++ library cannot provide required C++23 APIs.
printf '#include <expected>\n#include <bit>\nint main(){ std::expected<int,int> x=1; return *x-1; }\n' |
    "${CXX:-clang++}" -std=c++23 "$ARCH_FLAG" -x c++ -fsyntax-only -
cmake -S "$ROOT/sdk" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    "-DCMAKE_C_COMPILER=${CC:-clang}" "-DCMAKE_CXX_COMPILER=${CXX:-clang++}" \
    "-DCMAKE_C_FLAGS=$ARCH_FLAG" "-DCMAKE_CXX_FLAGS=$ARCH_FLAG" \
    -DREXGLUE_ENABLE_TRACY=OFF -DREXGLUE_BUILD_TESTS=OFF
cmake --build "$BUILD_DIR" --target rexglue --parallel "${JOBS:-2}"
