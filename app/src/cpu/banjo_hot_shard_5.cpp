// banjo-nx (2026-10-22): bulk localized copies, shard 5 of 12 (tools/localize_native.py --bulk writes
// app/generated/hot/banjo_hot_bulk_5.inc from app/src/cpu/hot/localized_bulk.txt; docs/enhancements.md).
#include "cpu/banjo_hot_prelude.h"

// mirrorsedge-nx (2026-11-29, run 155): Direct3D's IDirect3DQuery9::GetData (sub_8280D270, its localized copy in
// this shard) answered at once for occlusion queries. UE3 (sub_827AC7A8 / sub_827ACB38) calls it in a loop until it
// stops returning S_FALSE, and it returns S_FALSE until the ring's read pointer has passed the query: the native
// ring's executor runs a frame or more behind, so the render thread spun there ~18 % of its time (Prologue). The
// ring writes a fixed result for every query (me_native_system.cpp OcclusionQuery: end ZPass_A = 1000), so the value
// is known up front: the sum GetData makes of it, 1000 per tile record (1 with the device's flag at +10941 bit 1).
// Must come before banjo_hot_bulk_5.inc (TryCustomOverride is read by that copy's hook); if the tool ever moves
// 8280D270 to another shard, move this too (the start-up log line below says whether it runs).
#include "hot/n_8280D270.h"
#include "me/me_verify.h"
#include "me/mirrorsedge_occlusion.h"
extern std::atomic<uint64_t> g_banjo_game_frames;

REXCVAR_DEFINE_BOOL(mirrorsedge_query_instant, true, "Mirror's Edge",
                    "Occlusion queries answered at once in Direct3D's GetData with the result the native ring writes "
                    "for every query anyway (UE3 otherwise spins until the ring has passed the query). A/B target 72")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
// Run 161 (measurement): every occlusion query answered with this many samples instead (0 = all occluded: how much
// drawing Unreal's occlusion culling could save at most). -1 = the computed value above.
REXCVAR_DEFINE_INT32(mirrorsedge_query_fixed, -1, "Mirror's Edge",
                     "Test: the sample count every occlusion query returns in GetData (-1 = the ring's own value)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace banjo::hot {
template <>
[[gnu::always_inline]] inline bool TryCustomOverride<&n_8280D270::Native>(PPCContext& ctx, uint8_t* base) {
  static const bool on = REXCVAR_GET(mirrorsedge_query_instant);
  if (!on || !::me::native::AbOn(72)) return false;
  auto load32 = [base](uint32_t a) {
    uint32_t v;
    std::memcpy(&v, base + a, 4);
    return __builtin_bswap32(v);
  };
  const uint32_t query = ctx.r3.u32;
  const uint8_t flags = base[query + 20];
  if (!(flags & 0x40) || load32(query + 4) != 9) return false;  // not issued, or not an occlusion query
  const uint32_t device = load32(query);
  static const int32_t fixed = REXCVAR_GET(mirrorsedge_query_fixed);
  uint32_t value = fixed >= 0 ? uint32_t(fixed) : (base[device + 10941] & 2) ? 1u : 1000u * load32(query + 148);
  // mirrorsedge_occlusion_real (me/mirrorsedge_occlusion.h): 0 when every primitive of this query was last seen hidden.
  if (const int mode = ::me::occlusion::g_mode.load(std::memory_order_relaxed); mode != 0 && fixed < 0) {
    namespace oc = ::me::occlusion;
    const uint32_t now = uint32_t(g_banjo_game_frames.load(std::memory_order_relaxed));
    const bool hidden = oc::AllHidden(load32(query + 0x1C) & 0x1FFFFFFFu, now, 8);
    oc::g_answered.fetch_add(1, std::memory_order_relaxed);
    if (hidden) {
      oc::g_answered_zero.fetch_add(1, std::memory_order_relaxed);
      if (mode == 2 && ::me::native::AbOn(73)) value = 0;
    }
    static uint32_t logged = 0;
    if (logged < 12 && (now & 255) == 0) {
      ++logged;
      REXLOG_INFO("[native] real occlusion: GetData query {:08X} record {:08X} frame {} hidden {}", query,
                  load32(query + 0x1C), now, hidden);
    }
  }
  const uint32_t swapped = __builtin_bswap32(value);
  std::memcpy(base + ctx.r4.u32, &swapped, 4);
  base[query + 20] = uint8_t((flags & 0x7F) | 0x80);  // as GetData marks a result it has read
  ctx.r3.u64 = 0;                                       // S_OK
  static std::atomic<bool> logged{false};
  if (!logged.exchange(true, std::memory_order_relaxed))
    REXLOG_INFO("[native] occlusion queries answered at once in GetData (mirrorsedge_query_instant): first {}", value);
  return true;
}
}  // namespace banjo::hot

#include "hot/banjo_hot_bulk_5.inc"
