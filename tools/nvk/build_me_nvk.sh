#!/usr/bin/env bash
# Asset-free reconstruction of the upstream's Horizon NVK dependency.
# Use a fresh output directory; --prepare-only verifies all patches without Docker.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
WORK="${NVK_WORK_DIR:-$ROOT/out/me-nvk}"
CARBON_COMMIT=280c6fef716b4f565b311a847eeccbdc88cde8dd
MESA_COMMIT=1a8c1a66d6fd8d65f10107c4627ffc3606ba5631
MODE="${1:---build}"
[[ "$MODE" == --prepare-only || "$MODE" == --build ]] || { echo "Usage: $0 [--prepare-only|--build]" >&2; exit 2; }
if [[ -e "$WORK" ]]; then
  echo "Use a fresh NVK_WORK_DIR (already exists: $WORK)" >&2
  exit 1
fi
mkdir -p "$WORK"
WORK="$(realpath "$WORK")"
CARBON="$WORK/carbon"
MESA="$CARBON/out/mesa-switch"
SDK="$CARBON/out/mesa-sdk"
checkout() {
  local url="$1" sha="$2" dir="$3"
  mkdir -p "$dir"
  git -C "$dir" init -q
  git -C "$dir" remote add origin "$url"
  git -C "$dir" fetch --depth=1 origin "$sha"
  git -C "$dir" checkout --detach -q FETCH_HEAD
  test "$(git -C "$dir" rev-parse HEAD)" = "$sha"
}
checkout https://github.com/Kaays/nfscarbon-nx.git "$CARBON_COMMIT" "$CARBON"
checkout https://github.com/danfromtico/mesa-switch.git "$MESA_COMMIT" "$MESA"
# The varying patch uses old-style .orig paths; normalize the header, not the hunks.
{
  echo 'diff --git a/src/nouveau/vulkan/nvk_shader.c b/src/nouveau/vulkan/nvk_shader.c'
  echo '--- a/src/nouveau/vulkan/nvk_shader.c'
  echo '+++ b/src/nouveau/vulkan/nvk_shader.c'
  tail -n +3 "$ROOT/tools/nvk/nvk_link_varyings.patch"
} > "$WORK/link-varyings.patch"
for patch in "$CARBON/mesa/mesa-switch-nfsmw.patch" "$WORK/link-varyings.patch" "$ROOT/tools/nvk/nvk_pool_kind.patch"; do
  echo "== Checking $(basename "$patch")"
  git -C "$MESA" apply --check "$patch"
  git -C "$MESA" apply "$patch"
done
chmod +x "$MESA"/*.sh
git -C "$MESA" diff --stat
{
  echo "carbon_commit=$CARBON_COMMIT"
  echo "mesa_commit=$MESA_COMMIT"
  sha256sum "$CARBON/mesa/mesa-switch-nfsmw.patch" "$ROOT/tools/nvk/nvk_link_varyings.patch" "$ROOT/tools/nvk/nvk_pool_kind.patch"
} > "$WORK/source-provenance.txt"
if [[ "$MODE" == --prepare-only ]]; then
  echo "All patches applied; no driver compiled."
  exit 0
fi
# Carbon's pinned script sees the dirty Mesa checkout and skips reapplying its base patch.
# It also supplies cross Rust fixes and copies the merged archive and dependency libraries.
bash "$CARBON/tools/build_mesa_wsl.sh"
test -s "$SDK/lib/libvulkan.a"
test -s "$SDK/lib/libexpat.a"
test -s "$SDK/lib/libzstd.a"
# Use the exact container compiler's binutils even if devkitPro is not installed on the host.
docker run --rm -v "$SDK/lib:/sdk" --entrypoint bash devkitpro-mesa-rust -ec '
  B=/opt/devkitpro/devkitA64/bin/aarch64-none-elf
  "$B-ranlib" /sdk/libvulkan.a
  "$B-objdump" -f /sdk/libvulkan.a > /tmp/nvk-objects.txt
  grep "file format" /tmp/nvk-objects.txt > /tmp/nvk-formats.txt
  if grep -v "elf64-littleaarch64" /tmp/nvk-formats.txt; then
    echo "Non-AArch64 object in NVK archive" >&2
    exit 1
  fi
  "$B-nm" -g --defined-only /sdk/libvulkan.a > /tmp/nvk-symbols.txt
  grep -E "[[:space:]]T[[:space:]]nvk_switch_next_memory_block_linear$" /tmp/nvk-symbols.txt
  "$B-gcc" --version > /sdk/compiler-version.txt
'
docker image inspect devkitpro-mesa-rust --format '{{.Id}}' > "$SDK/container-image-id.txt"
cp "$WORK/source-provenance.txt" "$SDK/"
(cd "$SDK" && sha256sum lib/*.a > SHA256SUMS)
echo "NVK SDK: $SDK"
