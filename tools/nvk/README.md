# NVK patches

The Switch build links a static NVK (Mesa's Vulkan driver for NVIDIA, with a Horizon backend) from
`dl/nfscarbon/out/mesa-sdk/lib/libvulkan.a`. Two local changes on top of it:

- `nvk_link_varyings.patch` (2026-11-29): links the last pre-raster stage to the fragment shader of the same
  pipeline, so vertex outputs no fragment shader reads are not stored (about a third of the scene's GPU time).
- `nvk_pool_kind.patch` (2026-11-30): `nvk_switch_next_memory_block_linear()` makes the next vkAllocateMemory on
  that thread map the memory's own VA with GENERIC_16BX2 (flag NVKMD_MEM_VA_KIND_ONLY, layout left open), and
  vkBindImageMemory of a plane of that kind into such memory uses the memory's VA + offset with no ioctl. The
  texture pool asks for it when masseffect_native_textures_pool_block_linear is on.

Hunk line numbers are those of the Switch Mesa tree. Each changed object was rebuilt with that tree's
`builddir-switch/compile_commands.json` and replaced in libvulkan.a (`aarch64-none-elf-ar r`, then ranlib);
docs/mirrorsedge-notes.md has the details.

## Fork build (batch 005)
Run `bash tools/nvk/build_me_nvk.sh --prepare-only` to check all patches on fresh pinned sources without Docker, or `bash tools/nvk/build_me_nvk.sh --build` to build using Carbon's upstream Docker/Rust recipe. Use a new NVK_WORK_DIR for each attempt. No game data required.

Pinned source candidates: Kaays/nfscarbon-nx 280c6fef716b4f565b311a847eeccbdc88cde8dd and danfromtico/mesa-switch 1a8c1a66d6fd8d65f10107c4627ffc3606ba5631. The former explicitly identifies the latter as its dependency; the exact Carbon checkout used in the original Mirror's Edge builds is not recorded. Patch applicability and hardware equivalence remain to be verified.

The SDK output is out/me-nvk/carbon/out/mesa-sdk. The script checks AArch64 objects, required block-linear symbol, dependencies, and records archive hashes, source commits and Docker image ID. The Docker base image/package versions are not pinned; reproducibility is source-level only. CI has separate patch and build jobs, not an NRO link or console test. Keep driver/source notices and provide corresponding source for distributed binaries under applicable licenses.
