#!/bin/bash
# Builds the native renderer's shader package (banjo_shaders.mesp + .idx) from dumped shader containers, with the
# masseffect-nx toolchain (shaders/: XenosRecomp with MASSEFFECT_RECOMP, masseffect_hlsl front end, me_pack_shaders).
#
#   tools/build_shader_library.sh <dump folder> [<dump folder> ...]
#
# Dump folders: the "shaders" folders the game writes next to the exe with dump_guest_shaders = true
# (constructor shaders vs_*/ps_*.bin) and banjo_volcar_shaders_en_sitio = true (in-place shaders v_*/p_*.bin).
# Output: out/shaders/banjo_shaders.mesp (+ .idx). Copy both next to renut.exe / the NRO.
# Windows version of shaders/tools/build_shader_spirv.sh: no symlinks, MSYS2 clang, DXC from the
# UnleashedRecomp-NX tree, one translator process per container so one crash does not stop the rest.
# (find, not ls globs: a whole-game harvest has more files than the argument limit allows.)
set -euo pipefail
RAIZ=$(cd "$(dirname "$0")/.." && pwd)
SHADERS="$RAIZ/shaders"; XENOS="$SHADERS/XenosRecomp"; SDK="$RAIZ/sdk"
OUT="${ME_SHADER_OUT:-$RAIZ/out/shaders}"
# mirrorsedge-nx (2026-11-28): also runs on Linux (host clang++, the tree's DXC 1.8 wrapper dxc-linux, no -static).
case "$(uname -s)" in
  MINGW*|MSYS*|CYGWIN*)
    CXX=${CXX:-/c/devkitPro/msys2/clang64/bin/clang++.exe}
    DXC=${DXC:-/c/devkitPro/UnleashedRecomp-NX/tools/XenosRecomp/thirdparty/dxc-bin/bin/x64/dxc.exe}
    STATIC=-static ;;
  *)
    CXX=${CXX:-clang++}
    DXC=${DXC:-dxc}
    STATIC= ;;
esac
JOBS=${JOBS:-8}
[ $# -ge 1 ] || { echo "usage: $0 <dump folder> [...]"; exit 1; }
PYTHON=${PYTHON:-python3}
SPIRV_VAL=${SPIRV_VAL:-spirv-val}
[[ "$JOBS" =~ ^[1-9][0-9]*$ ]] || { echo "JOBS must be positive" >&2; exit 1; }
for tool in "$CXX" "$DXC" "$PYTHON" "$SPIRV_VAL"; do
  command -v "$tool" >/dev/null || { echo "Missing tool: $tool (set CXX, DXC, PYTHON or SPIRV_VAL as needed)" >&2; exit 1; }
done
mkdir -p "$(dirname "$OUT")"
mkdir "$OUT" || { echo "Use a fresh ME_SHADER_OUT directory; existing results are not overwritten." >&2; exit 1; }
OUT=$(cd "$OUT" && pwd)
mkdir -p "$OUT/in" "$OUT/hlsl" "$OUT/spirv" "$OUT/bin" "$OUT/tmp"
"$PYTHON" "$RAIZ/tools/me_gather_shader_dumps.py" "$OUT/in" "$@"

echo "== building tools"
"$CXX" -std=c++20 -O2 $STATIC -w -fms-extensions -include "$XENOS/pch_min.h" -I"$SHADERS" -I"$XENOS" \
  -I"$SDK/thirdparty/fmt/include" -I"$SDK/thirdparty/xxHash" -DFMT_HEADER_ONLY -DXXH_INLINE_ALL -DMASSEFFECT_RECOMP \
  "$SHADERS/tools/masseffect_hlsl.cpp" "$XENOS/shader_recompiler.cpp" -o "$OUT/bin/xenos_hlsl.exe" \
  > "$OUT/build_tools.log" 2>&1 || { echo "translator build failed, see $OUT/build_tools.log"; exit 1; }
"$CXX" -std=c++20 -O2 $STATIC -w -I"$SDK/thirdparty/xxHash" -I"$RAIZ/app/src/me/masseffect" \
  "$SHADERS/tools/me_pack_shaders.cpp" "$RAIZ/app/src/me/masseffect/masseffect_shader_library.cpp" \
  -o "$OUT/bin/me_pack_shaders.exe" >> "$OUT/build_tools.log" 2>&1 || { echo "packer build failed, see $OUT/build_tools.log"; exit 1; }

echo "== XenosRecomp (one process per container)"
traducir() {
  local f=$1 b; b=$(basename "$f" .bin)
  local t="$OUT/tmp/$b"; mkdir -p "$t/i"; cp "$f" "$t/i/"
  if "$OUT/bin/xenos_hlsl.exe" "$t/i" "$t/o" "$XENOS/shader_common.h" > "$t/log.txt" 2>&1 && [ -f "$t/o/$b.hlsl" ]; then
    mv "$t/o/$b.hlsl" "$OUT/hlsl/"; rm -rf "$t"
  else
    echo "$b $(tail -1 "$t/log.txt")" >> "$OUT/translate_failed.txt"
  fi
}
export -f traducir; export OUT XENOS
: > "$OUT/translate_failed.txt"
find "$OUT/in" -name '*.bin' -print0 | xargs -0 -r -P "$JOBS" -I{} bash -c 'set -e; traducir "$@"' _ {}
echo "   $(ls "$OUT/hlsl" | wc -l) translated, $(wc -l < "$OUT/translate_failed.txt") failed"

echo "== early alpha (tools/early_alpha.py: banjo_gpu_early_alpha)"
"$PYTHON" "$RAIZ/tools/early_alpha.py" "$OUT/hlsl"

echo "== DXC"
compilar() {
  local f=$1 b t x; b=$(basename "$f" .hlsl)
  case $b in ps_*) t=ps_6_6; x="";; *) t=vs_6_6; x=-fvk-invert-y;; esac
  "$DXC" -spirv -T $t -E main -HV 2021 -fspv-target-env=vulkan1.2 -fvk-use-dx-layout -Werror=parameter-usage $x \
    -Fo "$OUT/spirv/$b.spv" "$f" > /dev/null 2> "$OUT/spirv/$b.err" &&
    "$SPIRV_VAL" --target-env vulkan1.2 "$OUT/spirv/$b.spv" >> "$OUT/spirv/$b.err" 2>&1 &&
    rm -f "$OUT/spirv/$b.err" || rm -f "$OUT/spirv/$b.spv"
}
export -f compilar; export DXC SPIRV_VAL
find "$OUT/hlsl" -name '*.hlsl' -print0 | xargs -0 -r -P "$JOBS" -I{} bash -c 'set -e; compilar "$@"' _ {}
echo "   $(find "$OUT/spirv" -name '*.spv' | wc -l) compiled, $(find "$OUT/spirv" -name '*.err' | wc -l) failed"

# A partial harvest can be useful for diagnosis, but never label it complete.
shopt -s nullglob
inputs=("$OUT/in/"*.bin)
validated=("$OUT/spirv/"*.spv)
printf 'Validated %s of %s input containers\n' "${#validated[@]}" "${#inputs[@]}" | tee "$OUT/coverage.txt"
(( ${#validated[@]} > 0 )) || { echo "No validated shaders" >&2; exit 1; }
if (( ${#validated[@]} != ${#inputs[@]} )); then
  if [[ "${ME_ALLOW_PARTIAL_SHADERS:-0}" != 1 ]]; then
    echo "Incomplete translation; inspect translate_failed.txt and spirv/*.err. No package produced." >&2
    exit 1
  fi
  echo "PARTIAL: diagnostic package only; not campaign-validated." | tee -a "$OUT/coverage.txt"
fi
echo "== pack (only containers that compiled and validated)"
mkdir -p "$OUT/in_ok"
for s in "$OUT"/spirv/*.spv; do b=$(basename "$s" .spv); cp "$OUT/in/$b.bin" "$OUT/in_ok/"; done
"$OUT/bin/me_pack_shaders.exe" "$OUT/in_ok" "$OUT/spirv" "$OUT/banjo_shaders.mesp" 2>&1 | tee "$OUT/pack.log"
test -s "$OUT/banjo_shaders.mesp"
test -s "$OUT/banjo_shaders.mesp.idx"
ls -la "$OUT"/banjo_shaders.mesp*
