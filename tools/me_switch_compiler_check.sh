#!/usr/bin/env bash
# Asset-free compiler compatibility probe, not a game or NEON correctness test.
set -euo pipefail
DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
CXX="$DEVKITPRO/devkitA64/bin/aarch64-none-elf-g++"
CC="$DEVKITPRO/devkitA64/bin/aarch64-none-elf-gcc"
scratch="$(mktemp -d)"
trap 'rm -rf "$scratch"' EXIT
flags=(-O2 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -ftls-model=local-exec -fPIE -mearly-ra=none -mno-outline-atomics)
"$CXX" --version
"$CC" --version
cat > "$scratch/probe.cpp" <<'CPP'
#include <arm_neon.h>
#include <expected>
#include <atomic>
extern "C" uint8x16_t table_lookup(uint8x16x2_t table, uint8x16_t indices) {
    return vqtbl2q_u8(table, indices);
}
std::expected<unsigned, int> atomic_probe(std::atomic<unsigned>& value) {
    return value.fetch_add(1, std::memory_order_relaxed);
}
CPP
cat > "$scratch/probe.c" <<'C'
#include <arm_neon.h>
uint8x16_t c_table_lookup(uint8x16x2_t table, uint8x16_t indices) {
    return vqtbl2q_u8(table, indices);
}
C
"$CXX" "${flags[@]}" -std=c++23 -c "$scratch/probe.cpp" -o "$scratch/probe-cxx.o"
"$CC" "${flags[@]}" -std=c11 -c "$scratch/probe.c" -o "$scratch/probe-c.o"
test -s "$scratch/probe-cxx.o"
test -s "$scratch/probe-c.o"
echo "devkitA64 compiler baseline accepted; console correctness and game linkage remain unverified."
