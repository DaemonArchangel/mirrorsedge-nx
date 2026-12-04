#!/usr/bin/env bash
# Actual packer/index reader using synthetic containers and ordinary GLSL, no game code.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/containers" "$tmp/spv"
python3 - "$tmp/containers" <<'PY'
import pathlib, struct, sys
root = pathlib.Path(sys.argv[1])
for name, signature in (("vs_test", 0x102A1101), ("ps_test", 0x102A1100)):
    (root / (name + ".bin")).write_bytes(struct.pack(">III", signature, 24, 4) + bytes(16))
PY
printf '#version 450\nvoid main() { gl_Position = vec4(0.0, 0.0, 0.0, 1.0); }\n' > "$tmp/test.vert"
printf '#version 450\nlayout(location=0) out vec4 color;\nvoid main() { color = vec4(1.0); }\n' > "$tmp/test.frag"
glslangValidator -V --target-env vulkan1.2 -o "$tmp/spv/vs_test.spv" "$tmp/test.vert"
glslangValidator -V --target-env vulkan1.2 -o "$tmp/spv/ps_test.spv" "$tmp/test.frag"
for spv in "$tmp/spv/"*.spv; do spirv-val --target-env vulkan1.2 "$spv"; done
lib=app/src/me/masseffect/masseffect_shader_library.cpp
for target in pack index; do
  if [[ "$target" == pack ]]; then source=shaders/tools/me_pack_shaders.cpp
  else source=shaders/tests/test_shader_index.cpp; fi
  "${CXX:-g++}" -std=c++20 -O2 -pthread -Isdk/thirdparty/xxHash "$source" "$lib" -o "$tmp/$target"
done
"$tmp/pack" "$tmp/containers" "$tmp/spv" "$tmp/test.mesp"
"$tmp/index" "$tmp/test.mesp" "$tmp/test.mesp.idx" --all
# Stage mismatch must be rejected, even if the SPIR-V itself is valid.
cp "$tmp/spv/ps_test.spv" "$tmp/spv/vs_test.spv"
if "$tmp/pack" "$tmp/containers" "$tmp/spv" "$tmp/wrong.mesp"; then
  echo "Unexpected acceptance of mismatched shader stage" >&2; exit 1
fi
test ! -e "$tmp/wrong.mesp"
