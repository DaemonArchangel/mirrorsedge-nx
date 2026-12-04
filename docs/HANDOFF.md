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

## Batch 002
- Batch 001 host verification run 47377785383: both jobs passed. Added C++ host test for launcher configuration merge and isolated release URLs to DaemonArchangel/mirrorsedge-nx; first redirect must match fork release prefix. No fork release published yet; use manual installation for development.
- Added bounded Swap interval telemetry directly at the Mirror's Edge D3DDevice_Swap hook. Logs [me-pacing] every existing 10-second report: sample count, conservative upper bounds for p50/p95/p99 (1 ms bins), >36 ms, >50 ms, >250 ms, max. First Swap excluded; overflow percentiles use maximum as conservative upper bound. This is Swap cadence, not physical display presentation. Long loads/HOME pauses must be excluded by route selection. No per-frame dynamic allocation or new lock, no added GPU work. Host test covers threshold, reset, overflow and percentile semantics; full integration pending NRO build.
- Added Switch launcher cross-build using devkitPro container and upload of launcher-only NRO. Toolchain currently rolling, not yet pinned; not a playable game artifact.
- Upstream notes confirm the actual released renderer is the Mass Effect-derived native PM4-ring Vulkan/NVK path (masseffect_renderer_native=true in play config), not the generic reNut Direct3D backend. Preserve it and the original user's play config for first measurements; inherited built-in defaults alone do not enable native PM4. A deko3d-only build has no working game rendering.
- Build inputs still missing: supported PAL XEX, external Horizon NVK static SDK from upstream's nfscarbon build, both patches under tools/nvk, host code generator and matching shader library. The base build docs are Katamari-oriented. Do not treat a successful launcher job as game compilation.

## Batch 003
- Previous batch: stock-profile, launcher-linux and swap-pacing passed; launcher-switch still running at inspection. No failed job observed.
- Added host generator build (tools/me_build_host.sh), CI build of the vendored SDK's rexglue target and CLI smoke checks. First build not yet verified; Linux compatibility may require fixes. No game data involved.
- Added XEX metadata preflight (tools/me_xex_preflight.py), checking XEX2 execution ID for Title 45410850, Media 426CA5A2, version 0.0.0.3, and recording SHA-256. Metadata matching is necessary, not proof of byte identity; exact trusted hash not established. Synthetic tests cover malformed and mismatched headers.
- Added local codegen wrapper (tools/me_codegen.sh) using documented host generator and image dump; refuses old generated files to avoid double post-processing. Run with own extracted PAL default.xex at app/assets/default.xex, optionally --sha256 <trusted hash>. No game-dependent CI or uploads.
- Added asset-free validation of the 30 renderer utility shaders using their CMake list and target environments, glslangValidator + spirv-val. These are not translated game shaders.
- Actual game build still requires the local XEX, Python dependencies for post-codegen, generated files and shader caches, patched Horizon NVK SDK and devkitPro compatible with the upstream build. Record exact compiler and SDK versions before performance comparisons. No performance claim or hardware NRO yet.

## Batch 004
- Batch 003 run 47380014418: 5/6 passed (both launchers, Swap tests, stock-profile, XEX metadata and all 30 utility shaders). Host-codegen failed in SDL3 configure at XTEST; added libxtst-dev and adjacent documented Linux dependencies. No game runtime failure was observed.
- Added tools/me_runtime_report.py and six synthetic regression tests. It reads the game's existing [native] ring and split lines, plus our new [me-pacing] lines, with independent explicit window selections. Example: python3 tools/me_runtime_report.py renut_001.log --pacing-skip 3 --pacing-count 6 --ring-skip 3 --ring-count 6. Optional split selection when split renderer is active. Pacing screen is conservative (>=1800 samples, each window p99 upper <=35ms, no >50ms intervals); it is not a campaign acceptance gate. No claim of aligned timestamps, pooled percentiles or physical display timing. Ring averages are means of windows, not frame-weighted. Use rex_profile.log separately for stock clocks, FPS and audio evidence.
- Host codegen compilation still must pass after dependency changes. Full NRO inputs are still absent; no rendering changes until we can benchmark the current game build. No performance gain claimed.

## Batch 005
- Batch 004 run 47380707130: 5/6 passed. SDL3 XTEST resolved; host configuration now fails on x11-xcb at sdk/src/ui/CMakeLists.txt:166. Add libx11-xcb-dev and libxcb1-dev. Audited direct SDK module CMake package calls (also wayland-client, already installed).
- Found the referenced Carbon NVK recipe (Kaays/nfscarbon-nx, pinned candidate 280c6fef716b4f565b311a847eeccbdc88cde8dd) and verified it specifies Mesa 1a8c1a66d6fd8d65f10107c4627ffc3606ba5631. Added fresh-source patch/build wrapper and separate NVK workflow. Apply NFSMW base patch then both existing Mirror's Edge patches before the build. Validate the resulting archive architecture and required symbol, record source and binary hashes. Exact upstream Carbon revision and toolchain are still unknown; source patch applicability, driver build, and NRO link are not yet verified. No game data included.
- Next: resolve host-codegen CI, verify NVK patch/build jobs, obtain supported local PAL XEX and matching shader library, then full game build. No measured FPS gain.

## Batch 006
- Batch 005 host run 47385881469: 5/6 passed. X11-XCB resolved, CMake configured and Ninja started actual compilation; missing FFmpeg config.h and libavutil/avconfig.h in vendored FFmpeg. Its source also expects libavutil/ffversion.h. All three are ignored generated files.
- Restore these via sdk/thirdparty/ffmpeg-overlay/prepare_headers.cmake; choose checked-in target config (including Switch-specific OS overrides), append existing WMV3 settings, generate public AV_HAVE macros from matching base and version from RELEASE. Keep files in build directory, expose via libavutil public include path. No FFmpeg version or codec source change. Added five platform header smoke checks in build-inputs CI. Full compiler and Switch library builds still unverified.
- NVK run 47385881317: prepare-patches passed (all three patches applied to pinned sources); build-nvk still in progress at inspection. Do not restart unnecessarily. No verified archive yet.
- Remaining game build inputs unchanged; no hardware test or performance gain claimed.

## Batch 007
- Host run 47387264547: five jobs passed including all platform FFmpeg header smoke checks; host compiler built through step 545/807. Failure in sdk/src/core/memory.cpp: _mm_shuffle_epi8 requires SSSE3. SDK's own linux-amd64 CMake preset uses -march=x86-64-v2, so restore that baseline in the host wrapper; Linux AArch64 uses -march=armv8-a. No Switch flags changed.
- Added host compiler packaging (tools/me_package_host.sh), includes librexruntime.so and other built shared libs, checks ldd and CLI from a separate scratch directory, records hashes and commit. CI now uploads a tar.gz instead of a standalone executable. System dependencies may still be needed on another distribution; use matching Ubuntu environment. Codegen wrapper handles architecture-specific paths, colocated libs and forces regeneration on a fresh tree.
- NVK run 47385881317 still compiling at inspection; patch job green. Leave it running. Full game inputs still missing, no performance gain measured.

## Batch 008
- Host run 47388862818: SIMD fix succeeded; host compiler reached 693/807, failed because Clang 18/libstdc++ combination did not expose std::expected. Move host CI to Clang 19 + GCC 14 standard library, add early C++23 compile probe. No change to game/runtime code or ARM64 flags. Host compiler still unverified.
- Switch launcher failed before compilation on HTTP 403 from pkg.devkitpro.org. Last successful launcher run showed all requested packages were preinstalled in the same container digest. Pin that digest, check installed packages first, retry package sync only when missing. No bypass of package verification.
- NVK run 47385881317 completed successfully, artifact me-nvk-sdk ID 15867643611 (24.3 MB). Added separate asset-free Switch SDK runtime workflow reusing this artifact, verifying hashes and building rexruntime + startup objects against NVK configuration. It does not yet link the driver or make a game NRO. The artifact has seven-day retention; refresh the pinned run reference if expired. No exact runtime/driver compiler ABI equivalence established yet.
- No hardware performance claims; still need matching XEX and shader data for full game build.

## Batch 009
- Batch 008 host run 47390262070: five jobs passed at inspection including Switch launcher (no unnecessary package sync); host codegen still running. Runtime run 47390262072 downloaded correct NVK artifact and all three archive checksums passed; failed only because compiler-version.txt is under lib/, not SDK root. Fixed path.
- Added opt-in ME_NVK_LINK_PROBE to SDK and CI. Builds asset-free me_nvk_link_probe.nro with the same rex::nvk link interface and existing libelf stubs, requiring real Vulkan entrypoints and patched block-linear allocation symbol. It is a link/loader smoke probe, not a game, not a rendering benchmark and not full runtime integration. CI tests runtime static archive and the NRO; console execution not yet requested or verified.
- Fixed stale CMake cache behavior in tools/build_switch.sh: explicitly set NVK on/off and configure each invocation. Validate NVK archive path. Existing CMAKE_EXTRA behavior remains. Codegen removes old image dump before generation so a stale dump cannot pass preflight.
- Full game assets remain absent. No performance gain measured.

## Batch 010
- Host run 47391256779 fully green (6/6), CLI artifact 15869964564 and launcher artifact 15871560132. NVK hashes and metadata succeeded in runtime run 47391256538; CMake failed because standalone Horizon entered host SDK install/export rules referencing absent rexglue/rexcodegen targets.
- Fixed top-level SDK condition: host installation rules run only on non-Switch builds; nested SDK still exposes existing consumer interface. Runtime CI now includes rexgpu-xenos static library to cover more native GPU/runtime sources, still not full game linkage. No runtime compile or link success claimed.
- README distinguishes upstream OC results/releases from fork stock-clock target and current status. Added docs/ME_BUILD.md with confirmed CI artifacts, local game input/codegen steps, actual renderer selection, and provisional full build invocation. GCC 15.2 vs upstream GCC 16 settings may need further work. No game files or generated code published.

## Batch 011
- At inspection, batch 010 runtime run 47392603623 had downloaded and verified the pinned NVK SDK and was compiling; host run 47392603570 was also active. Previous host run 47391256779 is green. No new failure observed; do not retry active jobs solely because of elapsed time.
- GCC upstream introduced AArch64 -mearly-ra in GCC 14 (https://gcc.gnu.org/gcc-14/changes.html); GCC 15.2 support is therefore expected, not evidence of equivalent codegen or NVK ABI compatibility. Preserve the inherited miscompilation workaround. Add a CMake flag check in the game build and an asset-free C/C++ cross-compile check using the actual pinned launcher container, including C++23 expected, NEON table lookup, inline atomics and A57 flags. This is compile-only, not a runtime vector correctness test. CI pending.
- Correct host CI shell syntax checking: bash -n with multiple script arguments checks only the first script. Check each wrapper separately. No performance change or full game build claimed. Game executable and matching shader library remain missing.
