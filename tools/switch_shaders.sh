#!/usr/bin/env bash
# mirrorsedge-nx: Linux form of tools/switch_shaders.ps1 (same steps, same outputs), with XenosRecomp built standalone
# (out/xenos_recomp: cmake -S app/thirdparty/reblue-XenosRecomp -DXENOS_RECOMP_RENUT=ON -DXENOS_RECOMP_DXIL=OFF).
# Also writes the PC tree's shader_cache.cpp (out/pc-renut/renut_gpu) that tools/renut_switch_shader_cache.py reads,
# since the base's PC build is Windows-only.
#   bash tools/switch_shaders.sh
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
EXE="$ROOT/out/xenos_recomp/XenosRecomp/XenosRecomp"
COMMON="$ROOT/app/thirdparty/reblue-XenosRecomp/XenosRecomp/shader_common.h"
DUMP="$ROOT/out/renut_shader_dump"
WORK="$ROOT/out/deko3d_shaders"
PC="$ROOT/out/pc-renut"
[ -x "$EXE" ] || { echo "no $EXE: build XenosRecomp first"; exit 1; }
mkdir -p "$DUMP" "$PC/renut_gpu"
rm -rf "$WORK/early_alpha_hlsl" "$WORK/spirv"
mkdir -p "$WORK/early_alpha_hlsl" "$WORK/spirv"
cd "$ROOT"

BANJO_HLSL_DUMP_ONLY=1 "$EXE" "$DUMP" "$WORK/early_alpha_pass1.cpp" "$COMMON" "$WORK/early_alpha_hlsl"
python3 tools/renut_early_alpha.py "$WORK/early_alpha_hlsl"
BANJO_HLSL_OVERRIDE="$WORK/early_alpha_hlsl" BANJO_DEKO3D_SPIRV_DIR="$WORK/spirv" \
    "$EXE" "$DUMP" "$WORK/shader_cache_deko3d.cpp" "$COMMON"
python3 tools/deko3d_shaders.py --spirv "$WORK/spirv" --out "$WORK"
python3 tools/deko3d_glsl_opt.py --in "$WORK/glsl" --out "$WORK/glsl_opt"
python3 tools/deko3d_shader_package.py --glsl "$WORK/glsl_opt" --out app/out/renut_switch
"$EXE" "$DUMP" "$PC/renut_gpu/shader_cache.cpp" "$COMMON"
python3 tools/renut_switch_shader_cache.py --pc "$PC"
ls -la app/out/renut_switch
