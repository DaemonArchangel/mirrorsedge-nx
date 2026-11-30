#!/usr/bin/env python3
"""The launcher's disc image reader, checked: packs a folder into an Xbox 360 XDVDFS image (XGD2 layout), has the
Linux build extract it, whole and split into parts, and compares every file.

    python3 launcher/tests/xdvdfs_test.py                       the check (builds nothing: run make linux first)
    python3 launcher/tests/xdvdfs_test.py --pack DIR OUT.iso    packs DIR into OUT.iso (a stand-in disc for tests)
"""

import filecmp
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile

SECTOR = 2048
MAGIC = b"MICROSOFT*XBOX*MEDIA"
XGD2_BASE = 0x0FD90000
HERE = os.path.dirname(os.path.abspath(__file__))
LAUNCHER = os.path.join(HERE, "..", "build-linux", "mirrorsedge-launcher")


def pack(src, out, base=XGD2_BASE):
    """Writes src as an XDVDFS image; file data on even sectors (4 KB aligned: btrfs clones instead of copying)."""
    next_sector = [34]

    def alloc(size, even=False):
        if even and next_sector[0] % 2:
            next_sector[0] += 1
        s = next_sector[0]
        next_sector[0] += max(1, (size + SECTOR - 1) // SECTOR)
        return s

    files = []  # (sector, path)

    def table(path):
        names = sorted(os.listdir(path), key=lambda n: n.upper())
        info = []
        for n in names:
            p = os.path.join(path, n)
            if os.path.isdir(p):
                sector, size = table(p)
                info.append((n, sector, size, 0x10))
            else:
                size = os.path.getsize(p)
                sector = alloc(size, even=True) if size else 0
                if size:
                    files.append((sector, p))
                info.append((n, sector, size, 0x80))
        # The tree: the middle of each name range at the top. Entries written root first (the root is at offset 0),
        # each 4-byte aligned, none across a sector.
        children, order = {}, []

        def build(lo, hi):
            if lo >= hi:
                return None
            mid = (lo + hi) // 2
            order.append(mid)
            children[mid] = (build(lo, mid), build(mid + 1, hi))
            return mid
        build(0, len(info))
        offsets, pos = {}, 0
        for i in order:
            length = (14 + len(info[i][0].encode("latin-1")) + 3) & ~3
            if pos // SECTOR != (pos + length - 1) // SECTOR:
                pos = (pos // SECTOR + 1) * SECTOR
            offsets[i] = pos
            pos += length
        buf = bytearray(b"\xff" * max(SECTOR, (pos + SECTOR - 1) // SECTOR * SECTOR))
        for i, (n, sector, size, attr) in enumerate(info):
            name = n.encode("latin-1")
            left, right = (0 if c is None else offsets[c] // 4 for c in children[i])
            struct.pack_into("<HHIIBB", buf, offsets[i], left, right, sector, size, attr, len(name))
            buf[offsets[i] + 14:offsets[i] + 14 + len(name)] = name
            end = offsets[i] + 14 + len(name)
            buf[end:(end + 3) & ~3] = b"\x00" * (((end + 3) & ~3) - end)
        sector = alloc(len(buf))
        tables.append((sector, bytes(buf)))
        return sector, len(buf)

    tables = []
    root_sector, root_size = table(src)
    with open(out, "wb") as fh:
        vd = bytearray(SECTOR)
        vd[0:20] = MAGIC
        struct.pack_into("<II", vd, 20, root_sector, root_size)
        vd[0x7EC:0x7EC + 20] = MAGIC
        fh.seek(base + 32 * SECTOR)
        fh.write(vd)
        for sector, data in tables:
            fh.seek(base + sector * SECTOR)
            fh.write(data)
        for sector, path in files:
            with open(path, "rb") as f:
                size = os.fstat(f.fileno()).st_size
                done = 0
                while done < size:
                    done += os.copy_file_range(f.fileno(), fh.fileno(), size - done, done,
                                               base + sector * SECTOR + done)
        fh.truncate(base + next_sector[0] * SECTOR)


def split(image, parts):
    size = os.path.getsize(image)
    step = (size + parts - 1) // parts
    names = []
    with open(image, "rb") as f:
        for i in range(parts):
            name = "%s.%d" % (image, i + 1)
            with open(name, "wb") as out:
                f.seek(i * step)
                out.write(f.read(step))
            names.append(name)
    return names


def same_tree(a, b, skip=()):
    for root, dirs, names in os.walk(a):
        rel = os.path.relpath(root, a)
        if rel.split(os.sep)[0] in skip:
            continue
        for n in names:
            other = os.path.join(b, rel, n)
            if not os.path.isfile(other) or not filecmp.cmp(os.path.join(root, n), other, shallow=False):
                return "differs: %s" % os.path.join(rel, n)
        for d in dirs:
            if d not in skip and not os.path.isdir(os.path.join(b, rel, d)):
                return "missing folder: %s" % os.path.join(rel, d)
    return None


def check():
    if not os.path.exists(LAUNCHER):
        sys.exit("build it first: make -C launcher linux")
    rng = random.Random(7)
    work = tempfile.mkdtemp(prefix="xdvdfs-")
    try:
        src = os.path.join(work, "disc")
        os.makedirs(os.path.join(src, "TdGame", "CookedXenon"))
        os.makedirs(os.path.join(src, "TdGame", "Empty"))
        os.makedirs(os.path.join(src, "$SystemUpdate"))
        with open(os.path.join(src, "$SystemUpdate", "su.bin"), "wb") as f:
            f.write(b"x" * 100)
        with open(os.path.join(src, "default.xex"), "wb") as f:
            f.write(b"XEX2" + bytes(rng.getrandbits(8) for _ in range(5000)))
        with open(os.path.join(src, "TdGame", "zero.txt"), "wb"):
            pass
        with open(os.path.join(src, "TdGame", "big.tfc"), "wb") as f:  # crosses the 4 MB read chunk
            f.write(os.urandom((4 << 20) + 12345))
        for i in range(300):  # several sectors of directory table
            with open(os.path.join(src, "TdGame", "CookedXenon", "Package_%03d_with_a_long_name.xxx" % i), "wb") as f:
                f.write(os.urandom(rng.randrange(1, 9000)))
        image = os.path.join(work, "test.iso")
        pack(src, image)
        for parts in ([image], split(image, 3)):
            out = os.path.join(work, "out%d" % len(parts))
            subprocess.run([LAUNCHER, "--extract", *parts, out], check=True)
            problem = same_tree(src, out, skip=("$SystemUpdate",))
            assert problem is None, problem
            assert not os.path.exists(os.path.join(out, "$SystemUpdate")), "$SystemUpdate was extracted"
            print("ok: %d part(s)" % len(parts))
    finally:
        shutil.rmtree(work)


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "--pack":
        pack(sys.argv[2], sys.argv[3])
    else:
        check()
