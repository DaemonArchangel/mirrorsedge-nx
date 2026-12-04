#!/usr/bin/env python3
"""Validate the documented PAL executable's XEX2 execution ID and report its hash."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

EXECUTION_ID = 0x00040006
EXPECTED = (0x426CA5A2, 3, 0x45410850)

def read_execution_id(path):
    with path.open("rb") as f:
        size = path.stat().st_size
        raw = f.read(24)
        if len(raw) != 24 or raw[:4] != b"XEX2":
            raise ValueError("not a complete XEX2 header")
        count = struct.unpack_from(">I", raw, 20)[0]
        if count > 4096 or 24 + count * 8 > size:
            raise ValueError("invalid optional header table")
        headers = f.read(count * 8)
        offsets = [value for key, value in struct.iter_unpack(">II", headers)
                   if key == EXECUTION_ID]
        if len(offsets) != 1:
            raise ValueError("expected exactly one execution ID")
        offset = offsets[0]
        if offset < 24 + count * 8 or offset > size - 24:
            raise ValueError("execution ID outside valid file range")
        f.seek(offset)
        media, version, base_version, title, platform, executable_type, disc, discs, save = struct.unpack(
            ">IIIIBBBBI", f.read(24))
    return dict(media_id=f"{media:08X}", title_id=f"{title:08X}", version=version,
                base_version=base_version, disc=disc, disc_count=discs,
                expected_revision=(media, version, title) == EXPECTED)

def sha256(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("xex", type=Path)
    p.add_argument("--sha256", help="optional independently verified exact executable hash")
    a = p.parse_args()
    try:
        result = read_execution_id(a.xex)
        result["sha256"] = sha256(a.xex)
    except (OSError, ValueError, struct.error) as e:
        p.exit(2, f"XEX preflight: {e}\n")
    result["hash_matches"] = None if a.sha256 is None else result["sha256"] == a.sha256.lower()
    print(json.dumps(result, indent=2))
    if not result["expected_revision"] or result["hash_matches"] is False:
        p.exit(1, "Unsupported XEX metadata or hash mismatch; do not generate with the current hook addresses.\n")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
