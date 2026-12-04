// Differential test of production PM4 constant run helper, no game data.
#include "me_pm4_runs.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

using namespace me::native;

int main() {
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
            std::exit(1);
        }
        ++cases;
    };
    for (unsigned align = 0; align < 4; ++align)
        for (unsigned mode = 0; mode < 4; ++mode) {
            for (uint32_t boundary : {first, 0x4400u, 0x4800u, end}) {
                for (int delta = -8; delta <= 8; ++delta) {
                    const int index = int(boundary) + delta;
                    if (index < int(first) || index > int(end)) continue;
                    for (uint32_t count = 0; count <= 17 && index + count <= end; ++count)
                        check(index, count, align, mode);
                }
            }
            check(first, end - first, align, mode);
            for (unsigned k = 0; k < 100; ++k) {
                const uint32_t index = first + rng() % (end - first);
                check(index, rng() % (end - index + 1), align, mode);
            }
        }
    std::printf("PM4 run differential: %u cases, no mismatches\n", cases);
}
