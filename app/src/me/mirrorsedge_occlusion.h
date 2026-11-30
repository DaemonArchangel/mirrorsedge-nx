// mirrorsedge-nx (2026-11-29, runs 161-): real occlusion query results for Unreal's primitive occlusion culling.
//
// Why. The ring answers every occlusion query with a fixed "1000 samples" (me_native_system.cpp OcclusionQuery), so
// Unreal (sub_827AC7A8) never culls a primitive hidden behind another one: the Prologue's city view draws ~2100 draws
// a frame, and with every query answered "0 samples" (run 161, a ceiling only) ~400. The game's render thread costs
// ~11 us a draw and is the frame's limit there.
//
// What. The query's box draws (UE3 batches primitives' bounds into one query, FOcclusionQueryBatcher sub_827AD248)
// are drawn for real inside a Vulkan occlusion query (masseffect_native_targets.cpp; they were skipped as draws that
// write nothing), and the count goes back to the render thread here. The renderer runs a frame or two behind the
// game, so a query's own result is not there when Unreal reads it the next frame (GetData, banjo_hot_shard_5.cpp).
// Instead the render thread keeps, per primitive (the hash of the bounds it batched, banjo_hot_shard_4.cpp), the
// latest result any query that held it got; a query reads "0" only when every primitive in it was last seen hidden
// (and recently), otherwise the ring's own visible count. A primitive that comes out from behind a wall therefore
// shows up a few frames late (the latency of the results), never stays hidden.
//
// Identity of a result (run 174 on). Matching by frame numbers (runs 162-170) credited results to the wrong
// issue: the decoder's Swap count and the render thread's frame count drift apart by 0-2 frames, so in Escape only a
// third of the results matched and wrong ones drew black voids. Now both sides count per first tile record: the
// render thread numbers each issue it batches (NoteBatch), the renderer each EVENT_WRITE_ZPD end it decodes for that
// record (masseffect_native_targets.cpp OcclusionMark); the ring runs the render thread's commands in order, so the
// k-th result of a record belongs to its k-th issue. The frames only check it: a record whose result lands outside
// kLagMin..kLagMax frames of its issue has lost step and is never credited again (it stays "visible").
// mirrorsedge_occlusion_real: 0 = off (as before), 1 = the GPU results are made and counted but Unreal still reads
// "visible" (a measurement), 2 = Unreal reads them. In-run A/B target 73 (the off half: Unreal reads "visible").
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>
#include <rex/logging.h>

namespace me::occlusion {

// One query issue's GPU result.
struct Result {
  uint32_t record;   // the query's first tile record, end struct (address & 0x1FFFFFFF)
  uint32_t frame;    // the decoder's Swap count when the ZPD was decoded
  uint32_t seq;      // the how-manyth EVENT_WRITE_ZPD end of this record the decoder saw (from 1)
  uint32_t samples;  // samples that passed (Vulkan occlusion query, not precise: 0 or more)
  uint32_t draws;    // draws counted inside the begin/end pair
};

// 0 / 1 / 2 as mirrorsedge_occlusion_real; set at start-up by the renderer (the cvar lives in me_native_system.cpp).
inline std::atomic<int> g_mode{0};

// Results, from the thread that reads the GPU's work (targets' slot completion) to the render thread.
inline std::mutex g_lock;
inline std::vector<Result> g_results;
inline std::atomic<uint64_t> g_pushed{0}, g_dropped{0};

inline void Push(const Result& r) {
  std::lock_guard<std::mutex> l(g_lock);
  if (g_results.size() >= 65536) {  // the render thread stopped reading (menus): keep the newest
    g_dropped.fetch_add(g_results.size(), std::memory_order_relaxed);
    g_results.clear();
  }
  g_results.push_back(r);
  g_pushed.fetch_add(1, std::memory_order_relaxed);
}

inline void Drain(std::vector<Result>& out) {
  std::lock_guard<std::mutex> l(g_lock);
  out.swap(g_results);
  g_results.clear();
}

// Counters for the 10-s report (render thread side and renderer side).
inline std::atomic<uint64_t> g_issues{0}, g_matched{0}, g_unmatched{0}, g_zero{0}, g_answered_zero{0},
    g_answered{0}, g_pairs{0}, g_pairs_no_draw{0}, g_pairs_split{0}, g_no_room{0};
// Why a result found no issue: its record never batched, its issue already past the history, or its record out of
// step (g_desynced records; g_no_record: batches whose query had no record yet).
inline std::atomic<uint64_t> g_unmatched_record{0}, g_unmatched_old{0}, g_unmatched_other{0};
inline std::atomic<uint64_t> g_desynced{0}, g_no_record{0};
// Frames from an issue to its result (decoder Swap count - render thread frame), for the matched ones: index lag + 4.
constexpr int kLagMin = -2, kLagMax = 6;
inline std::atomic<uint64_t> g_lag[16];

// --- Render thread side (banjo_hot_shard_4.cpp's batcher hook, banjo_hot_shard_5.cpp's GetData) -------------------
// Only the game's render thread runs these (Unreal batches and reads its queries there): no locks.

// The newest kIssues issues of one query object: the frame each was batched in and the primitives (bounds hashes) it held.
struct Issue {
  uint32_t frame = UINT32_MAX;
  uint32_t seq = 0;  // the how-manyth issue of its record
  std::vector<uint64_t> keys;
};
constexpr uint32_t kIssues = 16;  // was 4 (run 163): a result comes back 3-6 frames after its issue
struct QueryIssues {
  Issue issue[kIssues];
  uint32_t newest = 0, count = 0;
  bool lost = false;  // out of step with the decoder's count: never credited
};
// What the latest result said about a primitive.
struct Seen {
  uint32_t frame;  // of the issue the result belonged to
  bool zero;
};
inline std::unordered_map<uint32_t, QueryIssues> g_queries;      // first tile record (& 0x1FFFFFFF) -> its issues
inline std::unordered_map<uint64_t, Seen> g_seen;                 // bounds hash -> latest result
inline std::vector<Result> g_drained;
inline uint32_t g_drained_frame = UINT32_MAX;

// sub_827AD248 (FOcclusionQueryBatcher::BatchPrimitive) added the primitive with these bounds to the batch of the
// query whose first tile record is `record`; `first` = it started the batch.
inline void NoteBatch(uint32_t record, uint64_t key, bool first, uint32_t frame) {
  QueryIssues& q = g_queries[record];
  if (first || q.issue[q.newest].frame != frame) {
    q.newest = (q.newest + 1) % kIssues;
    q.issue[q.newest].frame = frame;
    q.issue[q.newest].seq = ++q.count;
    q.issue[q.newest].keys.clear();
    g_issues.fetch_add(1, std::memory_order_relaxed);
  }
  q.issue[q.newest].keys.push_back(key);
}

// The GPU results that came in, given to the primitives of the issues they belong to (once a frame).
inline void TakeResults(uint32_t now) {
  if (g_drained_frame == now) return;
  g_drained_frame = now;
  Drain(g_drained);
  for (const Result& r : g_drained) {
    const auto qq = g_queries.find(r.record);
    if (qq == g_queries.end()) {
      g_unmatched.fetch_add(1, std::memory_order_relaxed);
      g_unmatched_record.fetch_add(1, std::memory_order_relaxed);
      continue;
    }
    QueryIssues& q = qq->second;
    const Issue* issue = nullptr;
    if (!q.lost)
      for (const Issue& i : q.issue)
        if (i.frame != UINT32_MAX && i.seq == r.seq) issue = &i;
    const int32_t lag = issue ? int32_t(r.frame - issue->frame) : 0;
    // A result can only follow its issue: one numbered past the render thread's count means the counts parted too.
    if (!q.lost && (issue ? lag < kLagMin || lag > kLagMax : int32_t(r.seq - q.count) > 0)) {
      q.lost = true;
      g_desynced.fetch_add(1, std::memory_order_relaxed);
      static uint32_t logged = 0;
      if (logged++ < 12)
        REXLOG_INFO("[native] real occlusion: record {:08X} out of step: result {} (frame {}) vs issue frame {} "
                    "(render frame {}, {} issues)", r.record, r.seq, r.frame, issue ? issue->frame : 0u, now, q.count);
      issue = nullptr;
    }
    if (!issue) {
      g_unmatched.fetch_add(1, std::memory_order_relaxed);
      (q.lost ? g_unmatched_other : g_unmatched_old).fetch_add(1, std::memory_order_relaxed);
      continue;
    }
    g_lag[std::clamp(lag + 4, 0, 15)].fetch_add(1, std::memory_order_relaxed);
    g_matched.fetch_add(1, std::memory_order_relaxed);
    if (!r.samples) g_zero.fetch_add(1, std::memory_order_relaxed);
    for (uint64_t key : issue->keys) {
      Seen& s = g_seen[key];
      if (s.frame == 0 || int32_t(issue->frame - s.frame) >= 0) s = {issue->frame, r.samples == 0};
    }
  }
  g_drained.clear();
  if (g_seen.size() > 200000) g_seen.clear();  // a level change: start over
}

// GetData of `query` (its first tile record `record`): true when every primitive of its pending issue was last seen
// hidden, by a result of the last `age` frames.
inline bool AllHidden(uint32_t record, uint32_t now, uint32_t age) {
  TakeResults(now);
  const auto qq = g_queries.find(record);
  if (qq == g_queries.end() || qq->second.lost) return false;
  const Issue& pending = qq->second.issue[qq->second.newest];
  if (pending.keys.empty() || int32_t(now - pending.frame) > 2) return false;
  for (uint64_t key : pending.keys) {
    const auto s = g_seen.find(key);
    if (s == g_seen.end() || !s->second.zero || int32_t(now - s->second.frame) > int32_t(age)) return false;
  }
  return true;
}

inline uint64_t BoundsKey(const uint8_t* bounds) {  // the 24 bytes of origin and extent, as stored
  uint64_t h = 0x9E3779B97F4A7C15ull;
  for (int i = 0; i < 24; i += 4) {
    uint32_t w;
    std::memcpy(&w, bounds + i, 4);
    h = (h ^ w) * 0xFF51AFD7ED558CCDull;
    h ^= h >> 32;
  }
  return h | 1;
}

}  // namespace me::occlusion
