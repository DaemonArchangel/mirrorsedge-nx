#!/usr/bin/env python3
"""Compile and validate the renderer's utility shaders, using the game's actual CMake target list."""
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
def main():
    cmake = (ROOT/"app/CMakeLists.txt").read_text(encoding="utf-8-sig")
    names = re.search(r"foreach\(_shader (masseffect_edram_7e3_to_rgba8 [^\n]+)\)", cmake).group(1).split()
    special = re.search(r'if\(_shader MATCHES "(\^me_edram_\(stencil_to_buffer[^"]+)" OR _shader STREQUAL "me_depth_resolve_guestspace_msaa2"\)',cmake).group(1)
    folder = ROOT/"app/src/me/masseffect/shaders"
    with tempfile.TemporaryDirectory() as d:
        for name in names:
            sources = [folder/(name+"."+ext) for ext in ("comp","vert","frag")]
            sources = [x for x in sources if x.is_file()]
            if len(sources) != 1:
                raise RuntimeError(f"{name}: missing or ambiguous utility shader")
            env = "vulkan1.2" if re.fullmatch(special,name) or name=="me_depth_resolve_guestspace_msaa2" else "vulkan1.0"
            out = str(Path(d)/(name+".spv"))
            subprocess.run(["glslangValidator","-V","--target-env",env,"-o",out,str(sources[0])],check=True)
            subprocess.run(["spirv-val","--target-env",env,out],check=True)
    print(f"Validated {len(names)} renderer utility shaders")
if __name__ == "__main__":
    main()
