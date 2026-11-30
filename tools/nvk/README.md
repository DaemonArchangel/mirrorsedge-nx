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
