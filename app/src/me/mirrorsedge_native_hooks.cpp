// mirrorsedge-nx (2026-11-28): the PM4-ring native renderer's hooks (me_native_system.cpp, masseffect_renderer_native)
// at Mirror's Edge's Direct3D functions (XDK 2.0.7645, D3D9LTCG). banjo_me_hooks.cpp has the same hooks at Banjo's
// addresses and is not built here. Each hook only notes what the ring cannot say and runs the original; the notes are
// no-ops while the native renderer is off (no shader library loaded), so the emulated GPU path is unchanged.
//
// Found in the generated code (docs/mirrorsedge-notes.md, "The native renderer's hooks"):
//   sub_82817158  draw-time shader load (r3 device, r4 dirty bits): the only function that reads the bound vertex
//                 shader at device+12696 and the pixel shader at +12692; its callers are BeginVertices sub_82804938
//                 and the three draw functions below. It reads the vertex shader object's container at +872 (0x368)
//                 and its size at +896, the layout NoteShaderObject expects.
//   sub_82805338  D3DDevice_DrawVertices (device, type, start, count): writes DRAW_INDX 0xC0012201 with source
//                 select 0x80 (auto index).
//   sub_82805728  D3DDevice_DrawIndexedVertices (device, type, -, start index, index count): LTCG dropped
//                 BaseVertexIndex (r5 is never read), so the note passes 0 for it.
//   sub_82804DD0  D3DDevice_DrawVerticesUP (device, type, count, data, stride): calls BeginVertices, then the CRT's
//                 memcpy; Any360's MirrorsEdgeRewrite binds the same address (src/xdk_natives.cpp).
//   sub_82814DA8  D3DDevice_Swap: the only VdSwap caller. Counts game frames and prints the frame rate every 10 s.
//   sub_82814688  D3D's flip enqueue (CP interrupt callback): mirrorsedge_present_interval overrides the game's
//                 present interval (2 = its 30 fps cap) in its argument.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory.h>
#include <rex/ppc.h>
#include <rex/system/kernel_state.h>

#include "me/me_native_system.h"
#include "me/me_verify.h"

extern std::atomic<uint64_t> g_banjo_game_frames;  // katamari_keys.cpp

namespace {

inline uint32_t Load32(const uint8_t* base, uint32_t address) {
  uint32_t v;
  std::memcpy(&v, base + address, 4);
  return __builtin_bswap32(v);
}

constexpr uint32_t kDeviceVertexShader = 12696;
constexpr uint32_t kDevicePixelShader = 12692;

bool IsGuestObject(uint32_t a) { return a >= 0x40000000 && a < 0x7F000000; }

}  // namespace

REX_EXTERN(__imp__sub_82817158);
REX_HOOK_RAW(sub_82817158) {  // draw-time shader load
  const uint32_t device = ctx.r3.u32;
  if (IsGuestObject(device)) {
    me::native::NoteShaderObject(base, Load32(base, device + kDeviceVertexShader), true);
    me::native::NoteShaderObject(base, Load32(base, device + kDevicePixelShader), false);
  }
  __imp__sub_82817158(ctx, base);
}

REX_EXTERN(__imp__sub_82805338);
REX_HOOK_RAW(sub_82805338) {  // D3DDevice_DrawVertices
  me::native::NoteDrawCall(base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32);
  __imp__sub_82805338(ctx, base);
}

REX_EXTERN(__imp__sub_82805728);
REX_HOOK_RAW(sub_82805728) {  // D3DDevice_DrawIndexedVertices
  me::native::NoteDrawCall(base, ctx.r3.u32, ctx.r4.u32, 0, ctx.r6.u32, ctx.r7.u32);
  __imp__sub_82805728(ctx, base);
}

REX_EXTERN(__imp__sub_82804DD0);
REX_HOOK_RAW(sub_82804DD0) {  // D3DDevice_DrawVerticesUP
  me::native::NoteDrawCall(base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32);
  __imp__sub_82804DD0(ctx, base);
}

// mirrorsedge-nx (2026-11-28, the user's 60 fps goal): the game caps itself at 30 fps with Direct3D's present
// interval. Swap's flip reaches sub_82814688 (through the CP interrupt, r3 = front buffer address | interval << 8 |
// threshold percent), which queues the flip for vblank (previous flip + interval) at device+16572; the vblank handler
// sub_82814570 flips and clears the word the ring's WAIT_REG_MEM polls (1FC9B006 in the logs). The game runs at 2.
REXCVAR_DEFINE_INT32(mirrorsedge_present_interval, -1, "Mirror's Edge",
                     "Vblanks per frame for the game's flips: -1 = the game's own (2, 30 fps), 1 = 60 fps cap, "
                     "0 = flip at once")
    .range(-1, 15);

REX_EXTERN(__imp__sub_82814688);
REX_HOOK_RAW(sub_82814688) {  // D3D's flip enqueue (CP interrupt callback)
  const int32_t interval = REXCVAR_GET(mirrorsedge_present_interval);
  static bool logged = false;
  if (!logged) {
    logged = true;
    REXLOG_INFO("[frames] game present interval {} (mirrorsedge_present_interval {})", (ctx.r3.u32 >> 8) & 0xF,
                interval);
  }
  if (interval >= 0) ctx.r3.u64 = (ctx.r3.u32 & ~0xF00u) | (uint32_t(interval) << 8);
  __imp__sub_82814688(ctx, base);
}

// mirrorsedge-nx (2026-11-28, console run 27): the scene at 1x MSAA in one tile pass. The game draws its 720p scene
// at 2x MSAA, which does not fit in EDRAM, so Direct3D's predicated tiling replays it in two tiles (1280x512 and
// 1280x208): every scene draw is made twice, and each tile starts with a clear through a 4x alias. The native
// renderer draws 1 sample per pixel anyway, so the 2x buys no picture, and with the ring thread the limit (about
// 30 us per draw) the doubled draws are the frame. (Xe-TdEngine.ini already says MaxMultisamples=1; the Xenon
// renderer does not read it.)
//   sub_827FFD60  the bound surface's RB_SURFACE_INFO (the word at +24, MSAA in bits 16-17) into the device's
//                 register shadow (+10368), from SetRenderTarget sub_82802938 and SetDepthStencilSurface
//                 sub_82802C80: the surfaces are made 1x there, in guest memory, so all of Direct3D (clears,
//                 resolves, tiling sizes) sees 1x.
//   sub_8280C3F0  D3DDevice_BeginTiling (r3 device, r4 flags, r5 count, r6 D3DRECT x1,y1,x2,y2 array): the tiles
//                 become one, their union, when it fits at 1x where the game's largest tile did at 2x.
REXCVAR_DEFINE_BOOL(mirrorsedge_msaa_1x, true, "Mirror's Edge",
                    "Draw the scene without MSAA in one tile pass instead of 2x MSAA in two predicated tiles (the "
                    "native renderer draws 1 sample either way)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace {

inline void Store32(uint8_t* base, uint32_t address, uint32_t v) {
  v = __builtin_bswap32(v);
  std::memcpy(base + address, &v, 4);
}

bool IsGuestAddress(uint32_t a) { return a >= 0x10000u && a < 0xFFFFFF00u; }

constexpr uint32_t kSurfaceInfo = 24;
constexpr uint32_t kDeviceRt0 = 12440, kDeviceDepth = 12456, kDeviceSurfaceInfo = 10368;

// Console run 29: the game sizes its scene surfaces for one 2x tile (1280x512), and Direct3D clips clears and resolves
// to a surface's size (the word at +36: width - 1 in bits 18-31, height - 1 in bits 3-17), so rows 512 on were drawn
// but never cleared or resolved. A 2x surface H rows tall covers the EDRAM tiles of 2H rows at 1x: the height is
// doubled, the footprint (and the game's EDRAM layout) stays the same. Only 2x surfaces are changed.
constexpr uint32_t kSurfaceSize = 36;

void SurfaceTo1x(uint8_t* base, uint32_t surface) {
  if (!IsGuestAddress(surface)) return;
  const uint32_t info = Load32(base, surface + kSurfaceInfo);
  if (((info >> 16) & 3) != 1) return;
  const uint32_t size = Load32(base, surface + kSurfaceSize);
  const uint32_t height = ((size >> 3) & 0x7FFFu) + 1, taller = std::min<uint32_t>(height * 2, 8192);
  Store32(base, surface + kSurfaceSize, (size & ~(0x7FFFu << 3)) | ((taller - 1) << 3));
  Store32(base, surface + kSurfaceInfo, info & ~0x30000u);
  static std::atomic<uint32_t> logged{0};
  if (logged.fetch_add(1, std::memory_order_relaxed) < 8)
    REXLOG_INFO("[msaa] surface {:08X} made 1x (RB_SURFACE_INFO {:08X}, {}x{} -> {}x{})", surface, info,
                ((size >> 18) & 0x3FFFu) + 1, height, ((size >> 18) & 0x3FFFu) + 1, taller);
}

// The tile rect a merged BeginTiling replaced with the union (0: none), and its words; the game's render thread only.
uint32_t g_merged_rects = 0;
uint32_t g_merged_saved[4];

void RestoreMergedTiles(uint8_t* base) {
  if (!g_merged_rects) return;
  for (uint32_t k = 0; k < 4; ++k) Store32(base, g_merged_rects + k * 4, g_merged_saved[k]);
  g_merged_rects = 0;
}

}  // namespace

REX_EXTERN(__imp__sub_827FFD60);
REX_HOOK_RAW(sub_827FFD60) {  // the bound surface's RB_SURFACE_INFO into the device
  static const bool on = REXCVAR_GET(mirrorsedge_msaa_1x);
  if (on) {
    SurfaceTo1x(base, ctx.r4.u32);
    if (IsGuestObject(ctx.r3.u32)) {
      SurfaceTo1x(base, Load32(base, ctx.r3.u32 + kDeviceRt0));
      SurfaceTo1x(base, Load32(base, ctx.r3.u32 + kDeviceDepth));
    }
  }
  __imp__sub_827FFD60(ctx, base);
}

REX_EXTERN(__imp__sub_8280C3F0);
REX_HOOK_RAW(sub_8280C3F0) {  // D3DDevice_BeginTiling
  static const bool on = REXCVAR_GET(mirrorsedge_msaa_1x);
  const uint32_t device = ctx.r3.u32, count = ctx.r5.u32, rects = ctx.r6.u32;
  const char* why = !on ? nullptr
      : count < 2 || count > 15 ? "tile count"
      : !IsGuestObject(device) || !IsGuestAddress(rects) ? "addresses"
      : (Load32(base, device + kDeviceSurfaceInfo) & 0x30000u) ? "the bound surface is still MSAA"
      : nullptr;
  int64_t x1 = INT32_MAX, y1 = INT32_MAX, x2 = INT32_MIN, y2 = INT32_MIN, largest = 0;
  if (on && !why) {
    for (uint32_t i = 0; i < count; ++i) {
      const int32_t r[4] = {int32_t(Load32(base, rects + i * 16)), int32_t(Load32(base, rects + i * 16 + 4)),
                            int32_t(Load32(base, rects + i * 16 + 8)), int32_t(Load32(base, rects + i * 16 + 12))};
      x1 = std::min<int64_t>(x1, r[0]);
      y1 = std::min<int64_t>(y1, r[1]);
      x2 = std::max<int64_t>(x2, r[2]);
      y2 = std::max<int64_t>(y2, r[3]);
      largest = std::max<int64_t>(largest, int64_t(r[2] - r[0]) * (r[3] - r[1]));
    }
    // The game laid EDRAM out for its largest tile at 2x MSAA (at least): their union at 1x must fit in that.
    if (x2 <= x1 || y2 <= y1 || (x2 - x1) * (y2 - y1) > 2 * largest) why = "the union does not fit";
  }
  static std::atomic<uint32_t> logged{0};
  if (on && logged.fetch_add(1, std::memory_order_relaxed) < 4)
    REXLOG_INFO("[msaa] BeginTiling: {} tiles, union {},{}-{},{}: {}", count, x1, y1, x2, y2,
                why ? why : "drawn as one tile");
  if (!on || why) {
    __imp__sub_8280C3F0(ctx, base);
    return;
  }
  // Console run 30: the game resolves each tile itself (sub_82374EA0: SetPredication(tile i), then a color and a
  // depth Resolve of rect i from the same static table, 0x820FDB98), so the union stays in rect 0 until EndTiling:
  // tile 0's resolves copy all of it, and tile 1's stay predicated out (there is no tile 1 any more).
  RestoreMergedTiles(base);
  g_merged_rects = rects;
  for (uint32_t k = 0; k < 4; ++k) g_merged_saved[k] = Load32(base, rects + k * 4);
  const int64_t u[4] = {x1, y1, x2, y2};
  for (uint32_t k = 0; k < 4; ++k) Store32(base, rects + k * 4, uint32_t(int32_t(u[k])));
  ctx.r5.u64 = 1;
  __imp__sub_8280C3F0(ctx, base);
}

REX_EXTERN(__imp__sub_8280C870);
REX_HOOK_RAW(sub_8280C870) {  // D3DDevice_EndTiling: the game's rect table gets its first rect back
  __imp__sub_8280C870(ctx, base);
  RestoreMergedTiles(base);
}

// mirrorsedge-nx (2026-11-29, run 129): Swap throttles the game to one frame ahead of the GPU. It saves the write
// pointer at device+14940 and the next Swap (in sub_828130F0, the new segment, or at its own end) waits in
// sub_82813C40 until the ring's read pointer has passed it. The ring's read pointer is the executor's (it moves when
// a ring window has been recorded), so the render thread waited ~6.6 ms a frame in the tutorial for the
// decoder/executor pipeline. With 2 it waits for the write pointer of the Swap before that one instead: two frames
// between the render thread and the executor. Resource reuse is guarded by the game's fences and segment read-pointer
// waits, which stay as they are; input latency grows by about a frame.
REXCVAR_DEFINE_INT32(mirrorsedge_swap_frames_ahead, 1, "Mirror's Edge",
                     "Frames the game's render thread may be ahead of the ring executor at Swap: 1 = the game's own "
                     "throttle, 2 = one more. In-run A/B target 60 (the off half: 1)")
    .range(1, 2)
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

REX_EXTERN(__imp__sub_82814DA8);
REX_HOOK_RAW(sub_82814DA8) {  // D3DDevice_Swap
  constexpr uint32_t kDeviceSwapPointer = 14940;
  static const bool two = REXCVAR_GET(mirrorsedge_swap_frames_ahead) >= 2;
  static uint32_t older = 0;  // the write pointer saved by the Swap before the last
  const uint32_t device = ctx.r3.u32;
  uint32_t saved = 0;
  if (two && IsGuestObject(device)) {
    saved = Load32(base, device + kDeviceSwapPointer);
    if (saved && older && me::native::AbOn(60)) Store32(base, device + kDeviceSwapPointer, older);
  }
  __imp__sub_82814DA8(ctx, base);
  if (two) older = saved;
  const uint64_t frames = g_banjo_game_frames.fetch_add(1, std::memory_order_relaxed) + 1;
  static auto last = std::chrono::steady_clock::now();
  static uint64_t last_frames = 0;
  const auto now = std::chrono::steady_clock::now();
  // 2026-11-30 (30 fps pacing): Swaps more than 36 ms apart (a 30 fps frame that missed its refresh) and the longest.
  static auto last_swap = now;
  static uint32_t late = 0;
  static double longest = 0;
  const double gap = std::chrono::duration<double, std::milli>(now - last_swap).count();
  last_swap = now;
  late += gap > 36.0;
  longest = std::max(longest, gap);
  const double seconds = std::chrono::duration<double>(now - last).count();
  if (seconds >= 10.0) {
    REXLOG_INFO("[frames] {} game frames in {:.1f} s: {:.2f} fps; {} over 36 ms, longest {:.1f} ms",
                frames - last_frames, seconds, double(frames - last_frames) / seconds, late, longest);
    last = now;
    last_frames = frames;
    late = 0;
    longest = 0;
  }
}

// mirrorsedge-nx (2026-11-29): the game checks each ini it reads against a table of {file name, SHA-1} in the image
// (the Coalesced.ini entry at 0x82000000 + 0x116002C - 44) and shows "Disc Read Error" on a mismatch. For local
// tests of a modified Coalesced.ini (console-logs/coalesced_set.py) this puts its SHA-1 in the table before the
// game's main thread starts (RenutApp::OnPostLaunchModule). Empty: the table is left alone.
REXCVAR_DEFINE_STRING(mirrorsedge_coalesced_sha1, "", "Mirror's Edge",
                      "Local testing: SHA-1 (40 hex digits) of a modified Coalesced.ini accepted instead of the "
                      "disc's")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

void MirrorsEdgePatchCoalescedHash() {
  const std::string hex = REXCVAR_GET(mirrorsedge_coalesced_sha1);
  if (hex.empty()) return;
  static constexpr char kName[] = "..\\TdGame\\Config\\Xenon\\Cooked\\Coalesced.ini";
  constexpr uint32_t kHash = 0x8316002C;
  uint8_t* const hash = rex::system::kernel_state()->memory()->TranslateVirtual(kHash);
  uint8_t sha[20];
  bool ok = hex.size() == 40 && std::memcmp(hash - sizeof(kName), kName, sizeof(kName)) == 0;
  for (size_t i = 0; ok && i < 20; ++i) {
    unsigned v = 0;
    ok = std::sscanf(hex.c_str() + 2 * i, "%2x", &v) == 1;
    sha[i] = uint8_t(v);
  }
  if (!ok) {
    REXLOG_ERROR("[mirrorsedge] mirrorsedge_coalesced_sha1: not 40 hex digits, or no Coalesced.ini entry at {:08X}",
                 kHash);
    return;
  }
  std::memcpy(hash, sha, 20);
  REXLOG_INFO("[mirrorsedge] Coalesced.ini SHA-1 in the game's table set to {}", hex);
}
