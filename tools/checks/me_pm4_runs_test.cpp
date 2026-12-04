// Differential test of production PM4 constant run helper, no game data.
#include "me_pm4_runs.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
#ifdef __SWITCH__
#include <switch.h>
#include <chrono>
#ifndef __ARM_NEON
#error Native PM4 probe requires real ARM NEON
#endif
#endif

using namespace me::native;

static int RunTests(FILE* log) {
    std::mt19937 rng(0x4d45);
    constexpr uint32_t first = 0x4000, end = 0x48c0;
    std::vector<uint32_t> original(end + 4), actual, expected;
    unsigned cases = 0;
    const auto check = [&](uint32_t index, uint32_t count, unsigned align, unsigned mode) {
        for (uint32_t r = first - 1; r <= end; ++r) original[r] = rng();
        actual = expected = original;
        std::vector<uint8_t> bytes(size_t(count) * 4 + align + 1);
        auto* guest = bytes.data() + align;
        std::vector<uint32_t> host(count);
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t r = index + i;
            uint32_t word = original[r];
            if (mode == 1 || (mode == 2 && (rng() & 3) == 0) ||
                (mode == 3 && i + 1 == count)) word ^= 0x1020304;
            host[i] = word;
            for (unsigned b = 0; b < 4; ++b)
                guest[size_t(i) * 4 + b] = uint8_t(word >> (24 - b * 8));
        }
        uint32_t i = 0;
        const auto want = ApplyRunReference(expected.data() + index, index, count,
                                             [&] { return host[i++]; });
        const auto got = ApplyRunRaw(actual.data(), index, count, guest);
        if (!(got == want) || actual != expected) {
            std::fprintf(stderr, "Mismatch index=%x count=%u alignment=%u mode=%u\n",
                         index, count, align, mode);
            if (log) {
                std::fprintf(log, "FAIL index=%x count=%u alignment=%u mode=%u\n",
                             index, count, align, mode);
                std::fflush(log);
            }
            return false;
        }
        ++cases;
        return true;
    };
    for (unsigned align = 0; align < 4; ++align)
        for (unsigned mode = 0; mode < 4; ++mode) {
            for (uint32_t boundary : {first, 0x4400u, 0x4800u, end}) {
                for (int delta = -8; delta <= 8; ++delta) {
                    const int index = int(boundary) + delta;
                    if (index < int(first) || index > int(end)) continue;
                    for (uint32_t count = 0; count <= 17 && index + count <= end; ++count)
                        if (!check(index, count, align, mode)) return 1;
                }
            }
            if (!check(first, end - first, align, mode)) return 1;
            for (unsigned k = 0; k < 100; ++k) {
                const uint32_t index = first + rng() % (end - first);
                if (!check(index, rng() % (end - index + 1), align, mode)) return 1;
            }
        }
    std::printf("PM4 run differential: %u cases, no mismatches\n", cases);
    if (log) std::fprintf(log, "PM4 run differential: %u cases, no mismatches\n", cases);
    return 0;
}

int main() {
#ifdef __SWITCH__
    consoleInit(nullptr);
    FILE* log = std::fopen("sdmc:/switch/me-pm4-native.log", "w");
    std::puts("Mirror's Edge NX: native NEON PM4 regression");
    if (log) {
        std::fputs("Native ARM NEON; Cortex-A57 build flags; no clock changes requested\n", log);
        std::fflush(log);
    }
    consoleUpdate(nullptr);
    const auto start = std::chrono::steady_clock::now();
    const int rc = RunTests(log);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start).count();
    std::printf("%s; suite duration %lld ms (not game performance)\n", rc ? "FAIL" : "PASS",
                static_cast<long long>(ms));
    if (log) {
        std::fprintf(log, "%s; suite duration %lld ms (not game performance)\n", rc ? "FAIL" : "PASS",
                     static_cast<long long>(ms));
        std::fclose(log);
    } else {
        std::puts("Unable to open SD log; report console result.");
    }
    std::puts("Press + to exit.");
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        consoleUpdate(nullptr);
    }
    consoleExit(nullptr);
    return rc;
#else
    return RunTests(nullptr);
#endif
}
