// banjo-nx (2026-10-22): bulk localized copies, shard 4 of 12 (tools/localize_native.py --bulk writes
// app/generated/hot/banjo_hot_bulk_4.inc from app/src/cpu/hot/localized_bulk.txt; docs/enhancements.md).
#include "cpu/banjo_hot_prelude.h"

// mirrorsedge-nx (2026-11-29, run 162): mirrorsedge_occlusion_real (me/mirrorsedge_occlusion.h). Unreal's
// FOcclusionQueryBatcher::BatchPrimitive (sub_827AD248; r3 = the batcher, r4 = the primitive's bounds: origin and
// extent, 24 bytes) returns the query the primitive's box goes into; the batcher's word at +0x20 counts the batch's
// primitives (1 = this one started it). The render thread notes which primitives each query issue held. Must come
// before banjo_hot_bulk_4.inc (the copy's hook reads TryCustomOverride).
#include <atomic>
#include "hot/n_827AD248.h"
#include "me/mirrorsedge_occlusion.h"
extern std::atomic<uint64_t> g_banjo_game_frames;

namespace banjo::hot {
template <>
[[gnu::always_inline]] inline bool TryCustomOverride<&n_827AD248::Native>(PPCContext& ctx, uint8_t* base) {
  if (::me::occlusion::g_mode.load(std::memory_order_relaxed) == 0) return false;
  const uint32_t batcher = ctx.r3.u32, bounds = ctx.r4.u32;
  if (bounds < 0x10000u || bounds > 0xFFFFFF00u) return false;
  const uint64_t key = ::me::occlusion::BoundsKey(base + bounds);
  n_827AD248::Native(ctx, base);
  uint32_t members, record = 0;
  std::memcpy(&members, base + batcher + 0x20, 4);
  // The returned query's first tile record (as GetData reads it, banjo_hot_shard_5.cpp): issues are counted per record.
  if (const uint32_t query = ctx.r3.u32; query >= 0x10000u && query <= 0xFFFFFF00u) {
    std::memcpy(&record, base + query + 0x1C, 4);
    record = __builtin_bswap32(record) & 0x1FFFFFFFu;
  }
  if (!record) {
    ::me::occlusion::g_no_record.fetch_add(1, std::memory_order_relaxed);
    return true;
  }
  ::me::occlusion::NoteBatch(record, key, __builtin_bswap32(members) == 1,
                             uint32_t(g_banjo_game_frames.load(std::memory_order_relaxed)));
  return true;
}
}  // namespace banjo::hot

#include "hot/banjo_hot_bulk_4.inc"
