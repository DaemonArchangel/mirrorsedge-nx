# Mirror's Edge NX — fork handoff

## Mandate (2026-12-04)
Full campaign, stable 30 FPS at unmodified system clocks on retail Switch OLED, Horizon/Atmosphere. No mandatory clock tools. Preserve game visuals; no silent gameplay or graphics cuts. Upstream baseline: ed8a8a88040326a818832e00cc3b8f5e5fab6a8c. Keep Vulkan/NVK and existing renderer initially. Upstream GPL and attribution preserved.

## Batch 001
- Disable built-in banjo_gpu_boost (the existing hook requests the official 460 MHz handheld GPU profile). Existing SD config may override it: explicitly set false for testing. Do not force clocks, change dock mode or use external OC. Actual stock policy depends on operation mode and system; record readback.
- Add host CI for Linux launcher/disc extraction and log parser tests. This is not an NRO build.
- Add tools/me_stock_report.py to screen consecutive existing SDK rex_profile.log windows for clocks and FPS. No new hot-path probes needed yet.
- Full game build blocked pending exact PAL XEX supplied locally, codegen and NVK SDK build inputs. Upstream docs/building.md is mostly Katamari-oriented; tools/build_switch.sh accepts NVK_SDK. Do not publish original game data or generated proprietary assets. Keep current renderer/config unchanged otherwise.

## Test procedure
1. Install an identified upstream build (or fork build when available), full-memory title takeover. Back up config and saves. Keep SD installation. Use unmodified disc Coalesced.ini. Disable all OC/Reverse-NX overrides; use the system's normal profile. Set banjo_gpu_boost=false, log_level="info", log_file_writer=true, switch_profile_stacks=false, banjo_cpu_profiler=false, banjo_stall_watch_seconds=0 in mirrorsedge.toml (replace existing keys, not duplicate). Keep present interval and graphics settings fixed and record them. Do not assume that the stock system clock is the same as an upstream test.
2. Warm shader cache, restart, then stand and traverse each fixed route separately. Capture at least 60 s of gameplay after warmup; ideally 3 repeats of 120 s. Start with prologue, Escape rooftops and Factory; include combat, reloads and streaming transitions. Note exact window indices, mode, build stamp, game revision, scene, clocks, temperature, resolution, cache state and visual/audio problems. Avoid screenshots during timing.
3. Retrieve logs/rex/rex_profile.log and normal runtime/stderr logs; preserve prior captures before relaunch. Example only, using the historical 1020/460.8/1600 profile IF actually the system's stock readback: python3 tools/me_stock_report.py rex_profile.log --clocks 1020 460.8 1600 --skip 3 --windows 12 --require-pass. Use actual verified stock rates and actual gameplay indices instead.
4. Window screening: >=60 valid seconds, time-weighted FPS >=29.9, no normal window below 29.5 FPS. Reject missing clocks/audio counters, non-normal A/B modes and short reports. Point clock samples cannot prove stock throughout. This is necessary but not sufficient: for the release gate also capture actual display cadence, p99 frame interval <=35 ms in steady play, 1% low >=28 FPS as a provisional target, no recurring >50 ms hitches, no visual/audio regressions, and complete campaign. Loading screens separate. Use native renderer pacing histogram only where confirmed active; do not confuse Swap timing with display timing.
5. Diagnostic pass separately: enable switch_profile_stacks or banjo_cpu_profiler with symbols for same build; do not compare sampled FPS against passive performance. GPU profile requires confirming the active backend. Measure logging overhead with paired runs.

## Hotspots / next steps
Upstream docs/mirrorsedge-notes.md run 93: 21.3 fps standing at 1020/460/1600, ~43 ms GPU, ~22.8 us per draw x1960 on ring thread. Not a current baseline. Run 186 at elevated clocks still dipped while traversing; latest notes address occlusion pop-in and descriptor exhaustion. Avoid aggressive occlusion correctness regressions. First rank hot functions and render passes from current stock data; inspect draw/PM4 dispatch, texture invalidation, EDRAM resolve-bias copies and memcpy/CRC. Separate GPU-bound vs CPU-bound routes. A/B one change at a time, re-train PGO after changed hot paths. Preserve an upstream rollback point. No performance improvement is claimed until hardware measurements.

## Open blockers
- No fork build or stock-clock capture verified yet.
- Host CI must pass; verify whether Actions are enabled on the fork.
- Reproduce game build with authorized local input and pinned external NVK toolchain before publishing a profile NRO.
