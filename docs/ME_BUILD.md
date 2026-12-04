# Mirror's Edge NX: fork build path
Status after batch 015 inspection: all three original diagnostic NROs compile/link in CI, and the NVK transfer execution probe passed on physical GM20B hardware with zero mismatches. Full game build, runtime consumer boot and graphics rendering remain unverified.

## 1. Verified asset-free artifacts
- Host CLI and shared libraries: [Host verification run 47391256779](https://github.com/DaemonArchangel/mirrorsedge-nx/actions/runs/47391256779), artifact rexglue-linux-host. Unpack the tar.gz and keep the CLI next to its shared libs. Ubuntu 24.04 x86-64-v2, Clang 19 / GCC 14 libraries.
- Patched NVK archive: [NVK SDK run 47385881317](https://github.com/DaemonArchangel/mirrorsedge-nx/actions/runs/47385881317), artifact me-nvk-sdk. Extract and run sha256sum -c SHA256SUMS in the extracted directory. It contains lib/libvulkan.a and dependency archives. See tools/nvk/README.md for rebuilding. CI artifacts expire.
- Switch launcher: host verification artifact mirrorsedge-launcher-nro. This is not the game NRO.
- Switch runtime and NVK loader probe: [Switch runtime run 47392603623](https://github.com/DaemonArchangel/mirrorsedge-nx/actions/runs/47392603623), artifact switch-runtime-static. Contains librexruntime.a, librexgpu-xenos.a and me_nvk_link_probe.nro. The latter checks loader entrypoints on hardware; no guest or rendering. Neither probe has been run on hardware. [Batch 012 runtime run 47394889666](https://github.com/DaemonArchangel/mirrorsedge-nx/actions/runs/47394889666) also passed, artifact 15874105991 includes me_runtime_link_probe.nro and its link map. Run probes using full-memory title takeover; the loader probe displays its result and exits with +, the runtime probe requests automatic shutdown through the SDK. [Batch 013 runtime run 47403039834](https://github.com/DaemonArchangel/mirrorsedge-nx/actions/runs/47403039834), artifact 15878202411, includes all three probes. me_nvk_execution_probe.nro checks a 4 KiB GPU transfer/readback and writes sdmc:/switch/me-nvk-execution.log. User hardware log confirms transfer PASS (no clock telemetry). [Batch 015 runtime run 47407520005](https://github.com/DaemonArchangel/mirrorsedge-nx/actions/runs/47407520005) passed; artifact 15880666618 includes all four probes, including me_nvk_graphics_probe.nro. It performs an offscreen 32x32 graphics draw and writes sdmc:/switch/me-nvk-graphics.log; hardware execution pending. None of these probes exercises game rendering.

## 2. Local game code generation
Use your own supported PAL disc extraction with app/assets/default.xex. Title ID 45410850, media ID 426CA5A2, version 0.0.0.3. Metadata checking is not proof of exact executable identity; a verified hash is still desirable.
On Linux:
```sh
REXGLUE=/absolute/path/to/rexglue/rexglue bash tools/me_codegen.sh
```
The wrapper refuses stale generated code, checks the executable metadata, regenerates the image, and runs post_codegen. Keep game data and generated code local, out of git and public CI.

## 3. Game shader library
The native PM4 renderer uses banjo_shaders.mesp and its .idx file next to the NRO. These are distinct from the 30 utility shaders validated in CI. Follow the harvesting and translation notes in docs/mirrorsedge-notes.md (initial shader library section) and tools/build_shader_library.sh. Matching shader library is required for the native renderer; CI has not rebuilt it from game data. For local rebuilds install DXC, spirv-val, Clang and Python (NumPy for early-alpha self-check); set DXC to the actual executable if not on PATH. Example: `DXC=/path/to/dxc ME_SHADER_OUT="$PWD/out/shaders-new" bash tools/build_shader_library.sh /path/to/dumps`. Output must be a new directory. The script rejects conflicting names, validates each SPIR-V module and refuses incomplete translation by default; ME_ALLOW_PARTIAL_SHADERS=1 explicitly opts into a diagnostic-only partial package. Coverage is relative to the supplied dump set, not the whole campaign.

## 4. Switch build (not yet verified end-to-end)
Use the original upstream game-specific settings as the baseline, not the generic Katamari instructions. Use a matching devkitA64/libnx installation, Ninja, CMake, Python, glslangValidator and the inherited renderer's host tools. The current wrapper takes an absolute NVK SDK path:
```sh
BUILD_DIR="$PWD/app/out/switch-nvk" NVK_SDK=/absolute/path/to/mesa-sdk bash tools/build_switch.sh 4
```
This is a candidate invocation, not a confirmed successful full build. The original app CMake includes inherited reNut tools and an early-register-allocation workaround. GCC introduced -mearly-ra in version 14; the app now checks that the compiler accepts -mearly-ra=none, and host CI cross-compiles an asset-free C/C++ probe with the pinned devkitA64 toolchain. CI's NVK toolchain used GCC 15.2.0; accepting compiler flags does not establish equivalent code generation or driver ABI compatibility. Do not silently reuse stale PGO data. No driver-stub-only build is suitable for the native PM4 path.

## 5. Baseline testing
Use the stock console clock policy, no sys-clk/horizon-oc or Reverse-NX overrides; use full-memory title takeover and the unedited game config. Check the SD-side overrides in mirrorsedge.toml: banjo_gpu_boost=false, masseffect_renderer_native=true, banjo_renderer="emulated" (upstream native PM4 path). Do not simply use the inherited defaults to infer actual renderer selection. See HANDOFF.md for measurement routes and logging controls. Keep original upstream files for a comparison baseline, and preserve saves. No 30 FPS result claimed yet.
