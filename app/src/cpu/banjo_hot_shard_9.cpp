// banjo-nx (2026-10-22): bulk localized copies, shard 9 of 12 (tools/localize_native.py --bulk writes
// app/generated/hot/banjo_hot_bulk_9.inc from app/src/cpu/hot/localized_bulk.txt; docs/enhancements.md).
#include "cpu/banjo_hot_prelude.h"

// mirrorsedge-nx (2026-11-30): the occlusion pass (sub_827AC7A8; r5 = the view, its r24) notes its view for
// mirrorsedge_occlusion_margin_* (me/mirrorsedge_occlusion.h Widen). Must come before banjo_hot_bulk_9.inc.
#include "hot/n_827AC7A8.h"
#include "me/mirrorsedge_occlusion.h"

namespace banjo::hot {
template <>
[[gnu::always_inline]] inline bool TryCustomOverride<&n_827AC7A8::Native>(PPCContext& ctx, uint8_t* base) {
  if (::me::occlusion::g_mode.load(std::memory_order_relaxed) == 0) return false;
  const uint32_t view = ctx.r5.u32;
  ::me::occlusion::g_view = view >= 0x10000u && view <= 0xFFFFF000u ? view : 0;
  n_827AC7A8::Native(ctx, base);
  ::me::occlusion::g_view = 0;
  return true;
}
}  // namespace banjo::hot

#include "hot/banjo_hot_bulk_9.inc"
