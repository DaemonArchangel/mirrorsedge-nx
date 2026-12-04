#!/usr/bin/env python3
"""Gather named local shader dumps without silent filename collisions."""
import argparse
from pathlib import Path
import shutil

def gather(out, folders):
    seen = {}
    if not out.is_dir() or any(out.iterdir()):
        raise ValueError("output must be an empty directory")
    for folder in folders:
        if not folder.is_dir():
            raise ValueError(f"missing dump folder: {folder}")
        for path in sorted(folder.glob("*.bin")):
            name = path.name
            if name.startswith(("vs_", "ps_")):
                pass
            elif name.startswith("v_"):
                name = "vs_i" + name[2:]
            elif name.startswith("p_"):
                name = "ps_i" + name[2:]
            else:
                continue
            if not path.is_file() or path.stat().st_size == 0:
                raise ValueError(f"empty or invalid shader: {path}")
            previous = seen.get(name)
            if previous is not None:
                if previous.read_bytes() != path.read_bytes():
                    raise ValueError(f"conflicting shader name {name}: {previous} vs {path}")
            else:
                seen[name] = path
    if not seen:
        raise ValueError("no recognized shader containers")
    for name, path in seen.items():
        shutil.copyfile(path, out / name)
    return len(seen)

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("out", type=Path)
    ap.add_argument("folders", type=Path, nargs="+")
    args = ap.parse_args()
    try:
        count = gather(args.out, args.folders)
    except (OSError, ValueError) as exc:
        ap.exit(1, f"{exc}\n")
    print(f"{count} unique named shader containers")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
