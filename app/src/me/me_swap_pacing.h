#pragma once
#include <array>
#include <cstdint>

// Single producer: the game's Swap hook. No allocation, locking or logging
// per sample. Millisecond ceiling bins are conservative for percentiles.
// Values above 250 ms are tracked separately; their percentile is bounded
// by the maximum, not silently clamped to 250.
namespace me::perf {
struct SwapPacing {
  static constexpr uint32_t kMaxBin = 250;
  std::array<uint32_t, kMaxBin + 1> bins{};
  uint32_t count = 0, overflow = 0, over36 = 0, over50 = 0;
  uint64_t max_us = 0;

  void Add(uint64_t us) {
    ++count;
    over36 += us > 36000;
    over50 += us > 50000;
    if (us > max_us) max_us = us;
    if (us > kMaxBin * 1000u) ++overflow;
    else ++bins[(us + 999u) / 1000u];
  }

  uint64_t PercentileUpperUs(uint32_t percent) const {
    if (!count || percent == 0 || percent > 100) return 0;
    const uint64_t rank = (uint64_t(count) * percent + 99u) / 100u;
    uint64_t seen = 0;
    for (uint32_t i = 0; i <= kMaxBin; ++i) {
      seen += bins[i];
      if (seen >= rank) return uint64_t(i) * 1000u;
    }
    return max_us;
  }
};
}  // namespace me::perf
