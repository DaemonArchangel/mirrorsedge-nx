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
#include <cctype>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory.h>
#include <rex/ppc.h>
#include <rex/system/kernel_state.h>

#define XXH_FORCE_MEMORY_ACCESS 0  // as in masseffect_native_draws.cpp
#define XXH_INLINE_ALL
#include <xxhash.h>

#include "TinySHA1.hpp"
#include "me/me_native_system.h"
#include "me/me_verify.h"
#include "me/me_swap_pacing.h"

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
  static auto last_swap = std::chrono::steady_clock::time_point{};
  static me::perf::SwapPacing pacing;
  if (last_swap != std::chrono::steady_clock::time_point{}) {
    const auto gap = std::chrono::duration_cast<std::chrono::microseconds>(now - last_swap).count();
    if (gap >= 0) pacing.Add(static_cast<uint64_t>(gap));
  }
  last_swap = now;
  const double seconds = std::chrono::duration<double>(now - last).count();
  if (seconds >= 10.0) {
    REXLOG_INFO("[frames] {} game frames in {:.1f} s: {:.2f} fps; {} over 36 ms, longest {:.1f} ms",
                frames - last_frames, seconds, double(frames - last_frames) / seconds, pacing.over36, double(pacing.max_us) / 1000.0);
    REXLOG_INFO("[me-pacing] swap samples {} p50 upper {:.3f} ms p95 upper {:.3f} ms p99 upper {:.3f} ms "
                "over36 {} over50 {} over250 {} max {:.3f} ms",
                pacing.count, double(pacing.PercentileUpperUs(50)) / 1000.0,
                double(pacing.PercentileUpperUs(95)) / 1000.0, double(pacing.PercentileUpperUs(99)) / 1000.0,
                pacing.over36, pacing.over50, pacing.overflow, double(pacing.max_us) / 1000.0);
    last = now;
    last_frames = frames;
    pacing = {};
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

// 2026-11-30 (owner's friend: Disc Read Error after a game update: an edited Coalesced.ini from one package, a toml
// without its checksum from another): the SHA-1 now comes from the Coalesced.ini on the card itself, so any ini runs
// with any toml; mirrorsedge_coalesced_sha1 is used only when the file can't be read.
void MirrorsEdgePatchCoalescedHash() {
  static constexpr char kName[] = "..\\TdGame\\Config\\Xenon\\Cooked\\Coalesced.ini";
  constexpr uint32_t kHash = 0x8316002C;
  uint8_t* const hash = rex::system::kernel_state()->memory()->TranslateVirtual(kHash);
  if (std::memcmp(hash - sizeof(kName), kName, sizeof(kName)) != 0) {
    REXLOG_ERROR("[mirrorsedge] no Coalesced.ini entry at {:08X}: its checksum left as it is", kHash);
    return;
  }
  // The game_root the game runs from: system memory's when the launcher moved it there (renut_app.h).
  constexpr char kIni[] = "TdGame/Config/Xenon/Cooked/Coalesced.ini";
  std::string path = std::string("nand:/mirrorsedge-nx/game_root/") + kIni;
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) {
    path = (rex::filesystem::GetExecutableFolder() / "game_root" / kIni).string();
    f = std::fopen(path.c_str(), "rb");
  }
  if (f) {
    sha1::SHA1 sha;
    uint8_t buf[65536];
    for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) sha.processBytes(buf, n);
    const bool failed = std::ferror(f) != 0;
    std::fclose(f);
    if (!failed) {
      sha.finalize(hash);
      REXLOG_INFO("[mirrorsedge] Coalesced.ini SHA-1 in the game's table set from {}", path);
      return;
    }
  }
  const std::string hex = REXCVAR_GET(mirrorsedge_coalesced_sha1);
  if (hex.empty()) return;
  uint8_t sha[20];
  bool ok = hex.size() == 40;
  for (size_t i = 0; ok && i < 20; ++i) {
    unsigned v = 0;
    ok = std::sscanf(hex.c_str() + 2 * i, "%2x", &v) == 1;
    sha[i] = uint8_t(v);
  }
  if (!ok) {
    REXLOG_ERROR("[mirrorsedge] mirrorsedge_coalesced_sha1: not 40 hex digits");
    return;
  }
  std::memcpy(hash, sha, 20);
  REXLOG_INFO("[mirrorsedge] Coalesced.ini SHA-1 in the game's table set to {} ({} not read)", hex, path);
}

// mirrorsedge-nx (2026-11-30, the owner: "replace ingame text about xbox 360 so it says Nintendo Switch"): the
// localized text (TdGame/Localization/Coalesced.<lang>) gets "Nintendo Switch" for "Xbox 360" as the game opens it
// (rex::filesystem::SetContentPatcher, served from memory; the files on the SD are not touched).
// The file: u32 BE count of strings, then name and text in turn, each an s32 BE length (negative: that many UTF-16LE
// characters, else bytes; both with the NUL) and the characters. The guest sees the size the directory listing gave,
// so the patched file keeps it: blank and ';' comment lines go (the ini reader skips them) and newlines at the end of
// the last text make up the rest. The game checks each ini against a {name, SHA-1} table in the image (the
// Coalesced.ini note above): the patched file's SHA-1 goes in its entry.
REXCVAR_DEFINE_BOOL(mirrorsedge_switch_text, true, "Mirror's Edge",
                    "The game's text says Nintendo Switch where it says Xbox 360 (patched as it is read)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace {

struct CoalescedString {
  bool wide;
  std::u16string text;  // without the NUL; a byte string's bytes widened
};

bool ParseCoalesced(const std::vector<uint8_t>& b, std::vector<CoalescedString>& out) {
  if (b.size() < 4) return false;
  const uint32_t count = Load32(b.data(), 0);
  size_t o = 4;
  for (uint32_t i = 0; i < count; ++i) {
    if (o + 4 > b.size()) return false;
    const int32_t n = int32_t(Load32(b.data(), uint32_t(o)));
    o += 4;
    CoalescedString s{n < 0, {}};
    const size_t chars = size_t(n < 0 ? -int64_t(n) : n), bytes = chars * (s.wide ? 2 : 1);
    if (o + bytes > b.size()) return false;
    for (size_t c = 0; c + 1 < chars; ++c)
      s.text += s.wide ? char16_t(b[o + 2 * c] | b[o + 2 * c + 1] << 8) : char16_t(b[o + c]);
    o += bytes;
    out.push_back(std::move(s));
  }
  return o == b.size();
}

void WriteCoalesced(const std::vector<CoalescedString>& strings, std::vector<uint8_t>& b) {
  b.clear();
  auto put32 = [&](uint32_t v) {
    for (int s = 24; s >= 0; s -= 8) b.push_back(uint8_t(v >> s));
  };
  put32(uint32_t(strings.size()));
  for (const CoalescedString& s : strings) {
    const int32_t chars = int32_t(s.text.size() + 1);
    put32(uint32_t(s.wide ? -chars : chars));
    for (char16_t c : s.text) {
      b.push_back(uint8_t(c));
      if (s.wide) b.push_back(uint8_t(c >> 8));
    }
    b.push_back(0);
    if (s.wide) b.push_back(0);
  }
}

size_t CoalescedBytes(const std::vector<CoalescedString>& strings) {
  size_t n = 4;
  for (const CoalescedString& s : strings) n += 4 + (s.text.size() + 1) * (s.wide ? 2 : 1);
  return n;
}

// "Xbox 360" (any case, a space or a no-break space between) -> "Nintendo Switch", "XBOX 360" -> "NINTENDO SWITCH".
int ReplaceXbox360(std::u16string& t) {
  int replaced = 0;
  auto lower = [](char16_t c) { return c >= 'A' && c <= 'Z' ? char16_t(c + 32) : c; };
  for (size_t i = 0; i + 8 <= t.size(); ++i) {
    if (lower(t[i]) != 'x' || lower(t[i + 1]) != 'b' || lower(t[i + 2]) != 'o' || lower(t[i + 3]) != 'x' ||
        (t[i + 4] != ' ' && t[i + 4] != 0xA0) || t[i + 5] != '3' || t[i + 6] != '6' || t[i + 7] != '0')
      continue;
    const bool upper = t[i + 1] == 'B';
    std::u16string with = upper ? u"NINTENDO SWITCH" : u"Nintendo Switch";
    with[8] = t[i + 4];
    t.replace(i, 8, with);
    i += with.size() - 1;
    ++replaced;
  }
  return replaced;
}

// Drops the blank and ';' comment lines of an ini text; how many characters went.
size_t DropBlankAndComments(std::u16string& t) {
  std::u16string out;
  out.reserve(t.size());
  for (size_t at = 0; at < t.size();) {
    size_t end = t.find(u'\n', at);
    end = end == std::u16string::npos ? t.size() : end + 1;
    size_t first = at;
    while (first < end && (t[first] == ' ' || t[first] == '\t' || t[first] == '\r' || t[first] == '\n')) ++first;
    if (first < end && t[first] != ';') out.append(t, at, end - at);
    at = end;
  }
  const size_t gone = t.size() - out.size();
  t.swap(out);
  return gone;
}

std::string Lower(std::string s) {
  for (char& c : s) c = c == '/' ? '\\' : char(std::tolower((unsigned char)c));
  return s;
}

bool WantsLocalization(const std::string& path) {
  const std::string p = Lower(path);
  const std::string tail = "localization\\coalesced.";
  return p.size() >= tail.size() + 3 && p.compare(p.size() - tail.size() - 3, tail.size(), tail) == 0;
}

// The rewrite itself: how many places say Nintendo Switch now (0: the file is left as it is, `why` says why if it
// is not just that nothing said Xbox 360). The bytes keep their size.
int SwitchText(std::vector<uint8_t>& bytes, std::string& why) {
  std::vector<CoalescedString> strings;
  if (!ParseCoalesced(bytes, strings)) {
    why = "not a coalesced file as expected";
    return 0;
  }
  // Not the PS3 strings (Localization\<LANG>\PS3.<lang>): this build never shows them, and in Spanish they leave
  // no room for the rest.
  int replaced = 0;
  for (size_t i = 1; i < strings.size(); i += 2)
    if (strings[i - 1].text.find(u"\\PS3.") == std::u16string::npos) replaced += ReplaceXbox360(strings[i].text);
  if (!replaced) return 0;
  for (size_t i = 1; i < strings.size(); i += 2) DropBlankAndComments(strings[i].text);
  // Newlines at the end of the last text of the right width make up the size.
  const size_t now = CoalescedBytes(strings);
  if (now > bytes.size()) {
    why = "the text with Nintendo Switch is " + std::to_string(now - bytes.size()) + " bytes over the file's size";
    return 0;
  }
  size_t missing = bytes.size() - now;
  for (size_t i = strings.size() - 1; missing && i > 0; i -= 2) {
    if (strings[i].wide && missing % 2) continue;
    strings[i].text.append(strings[i].wide ? missing / 2 : missing, u'\n');
    missing = 0;
  }
  if (missing) {
    why = "can't pad the text to the file's size";
    return 0;
  }
  WriteCoalesced(strings, bytes);
  return replaced;
}

bool PatchLocalization(const std::string& path, std::vector<uint8_t>& bytes) {
  const std::string name = path.substr(path.find_last_of("\\/") + 1);
  std::vector<uint8_t> patched = bytes;
  std::string why;
  const int replaced = SwitchText(patched, why);
  if (!replaced) {
    if (!why.empty()) REXLOG_WARN("[mirrorsedge] {}: {}, left as it is", name, why);
    return false;
  }
  // Its entry in the ini table: "..\TdGame\Localization\Coalesced.<ext>", NUL, SHA-1 (the table at 0x83160000).
  const std::string entry = "..\\TdGame\\Localization\\" + name;
  uint8_t* const table = rex::system::kernel_state()->memory()->TranslateVirtual(0x83160000);
  uint8_t* hash = nullptr;
  for (size_t o = 0; o + entry.size() + 21 <= 0x400 && !hash; ++o)
    if (std::memcmp(table + o, entry.c_str(), entry.size() + 1) == 0) hash = table + o + entry.size() + 1;
  if (!hash) {
    REXLOG_WARN("[mirrorsedge] {}: no {} in the ini table, left as it is", name, entry);
    return false;
  }
  sha1::SHA1 sha;
  sha.processBytes(patched.data(), patched.size());
  sha.finalize(hash);
  bytes.swap(patched);
  REXLOG_INFO("[mirrorsedge] {}: Xbox 360 -> Nintendo Switch in {} places (its SHA-1 in the ini table updated)", name,
              replaced);
  return true;
}

}  // namespace

void MirrorsEdgeInstallSwitchText() {
  if (!REXCVAR_GET(mirrorsedge_switch_text)) return;
  rex::filesystem::SetContentPatcher({WantsLocalization, PatchLocalization});
}

// mirrorsedge-nx (2026-11-30, the owner: "replace controller glyphs"): the button prompts' font
// (UI_Fonts_Xbox.UI_Fonts_XboxButtons, in Startup_int.xxx) draws its characters from two 256x256 DXT5 pages, one for
// 480p and one for 720p and 1080p. The native renderer hands each such page here as it prepares it
// (masseffect_native_draws.cpp, after the byte order change); the font's pages are known by the XXH3 of their
// content, and get Xelu's Switch glyphs in the same cells (mirrorsedge_switch_buttons.inc, tools/me_switch_buttons.py).
REXCVAR_DEFINE_BOOL(mirrorsedge_switch_buttons, true, "Mirror's Edge",
                    "Button prompts show the Switch's buttons instead of the Xbox's");

namespace {
#include "mirrorsedge_switch_buttons.inc"
constexpr uint64_t kXboxButtonsLarge = 0x3438966445e8b2d0ull;  // UI_Fonts_XboxButtons' 720p/1080p page
constexpr uint64_t kXboxButtonsSmall = 0xf5aaebd1a2061a7full;  // and its 480p page
}  // namespace

// The Controls screen's picture (TdUIResources_Xbox.360Pad, 1024x1024 DXT5: the Xbox 360 pad and the lines to the
// labels) -> switch_pad.dds beside the NRO, made by tools/me_switch_pad.py from a photo of a Switch (not in the
// repository: the photo is Nintendo's). No file: the Xbox picture stays.
REXCVAR_DEFINE_BOOL(mirrorsedge_switch_pad, true, "Mirror's Edge",
                    "The Controls screen shows switch_pad.dds (beside the NRO) instead of the Xbox 360 pad");

namespace {
constexpr size_t kPadBytes = 1024 * 1024;
constexpr size_t kPadRow = 70 * 256 * 16;                 // block row 70 (4 KB): a cheap test before the whole MB
constexpr uint64_t kXboxPadRow = 0x8ca7ced8f91eb3d3ull;
constexpr uint64_t kXboxPad = 0x66d4d38df387ff25ull;

bool SwitchPad(uint8_t* page) {
  if (!REXCVAR_GET(mirrorsedge_switch_pad) || XXH3_64bits(page + kPadRow, 4096) != kXboxPadRow ||
      XXH3_64bits(page, kPadBytes) != kXboxPad)
    return false;
  static std::vector<uint8_t> pad;  // the render thread only; read once
  static bool read = false;
  if (!read) {
    read = true;
    const std::string path = (rex::filesystem::GetExecutableFolder() / "switch_pad.dds").string();
    std::vector<uint8_t> dds(128 + kPadBytes);
    std::FILE* f = std::fopen(path.c_str(), "rb");
    const bool whole = f && std::fread(dds.data(), 1, dds.size(), f) == dds.size();
    if (f) std::fclose(f);
    uint32_t h = 0, w = 0;
    std::memcpy(&h, dds.data() + 12, 4);
    std::memcpy(&w, dds.data() + 16, 4);
    if (whole && std::memcmp(dds.data(), "DDS ", 4) == 0 && std::memcmp(dds.data() + 84, "DXT5", 4) == 0 &&
        w == 1024 && h == 1024)
      pad.assign(dds.begin() + 128, dds.end());
    REXLOG_INFO("[mirrorsedge] {}: {}", path,
                !f ? "not there, the Controls screen keeps the Xbox 360 pad"
                   : pad.empty() ? "not a 1024x1024 DXT5 DDS without mips, not used"
                                 : "the Controls screen's picture");
  }
  if (pad.empty()) return false;
  std::memcpy(page, pad.data(), kPadBytes);
  return true;
}
}  // namespace

bool MirrorsEdgeSwitchTextures(uint8_t* page, size_t bytes) {
  if (bytes == kPadBytes) return SwitchPad(page);
  if (bytes != 256 * 256 || !REXCVAR_GET(mirrorsedge_switch_buttons)) return false;
  const uint64_t hash = XXH3_64bits(page, bytes);
  const bool large = hash == kXboxButtonsLarge;
  if (!large && hash != kXboxButtonsSmall) return false;
  std::memset(page, 0, bytes);  // all-zero DXT5 blocks: transparent
  if (large)
    std::memcpy(page, kSwitchButtonsLarge, sizeof(kSwitchButtonsLarge));
  else
    std::memcpy(page, kSwitchButtonsSmall, sizeof(kSwitchButtonsSmall));
  // The pages have the face buttons by position (the Switch's B where the Xbox has A). By letter
  // (input_xbox_layout false): the A and B cells change places, and the X and Y ones. Row 0 of the page, 64 blocks
  // of 16 bytes a row; a cell is 32 texels on the large page and 16 on the small one. A change of the option shows
  // when the page is prepared again (next start).
  const bool by_letter = rex::cvar::GetFlagByName("input_xbox_layout") == "false";
  if (by_letter) {
    const size_t cell = large ? 8 : 4;  // blocks
    for (size_t row = 0; row < cell; ++row)
      for (size_t first : {size_t(0), size_t(2)}) {
        uint8_t* a = page + (row * 64 + first * cell) * 16;
        std::swap_ranges(a, a + cell * 16, a + cell * 16);
      }
  }
  static std::atomic<int> logged{0};
  if (logged.fetch_add(1) < 8)
    REXLOG_INFO("[mirrorsedge] button font page ({}) -> Switch buttons ({})", large ? "720p/1080p" : "480p",
                by_letter ? "by letter" : "by position");
  return true;
}
