#!/usr/bin/env python3
"""mirrorsedge-nx (2026-11-28): decompress Mirror's Edge's Xbox 360 Unreal Engine 3 packages (TdGame/CookedXenon/*.xxx)
into plain uncompressed packages, so tools/renut_shader_dump.py can find the shader containers in their ShaderCache
objects. A host tool, not shipped; reads the game folder, never writes to it.

The format (big endian, file version 536, licensee 41):
  - the package summary (tag 0x9E2A83C1, ..., CompressionFlags, then the chunk table: count and per chunk
    UncompressedOffset, UncompressedSize, CompressedOffset, CompressedSize, then PackageSource and
    AdditionalPackagesToCook). CompressionFlags is 2 (UE3 COMPRESS_LZO) in 1455 files and 0 in 2; no file uses LZX.
  - each chunk at CompressedOffset: tag 0x9E2A83C1, block size (0x20000), compressed and uncompressed size, then a
    (compressed, uncompressed) size pair per block, then the blocks, each a separate LZO1X stream (system liblzo2).
The output is the summary with an empty chunk table and the compression flags cleared, then the chunks' data at their
UncompressedOffset: the package as the engine sees it after loading. Uncompressed packages are copied as they are.

  python tools/me_unpack.py --game <game folder> --out out/me_unpacked
"""
import argparse
import ctypes
import os
import struct
import sys

TAG = 0x9E2A83C1
PKG_STORE_COMPRESSED = 0x02000000
COMPRESS_LZO = 2

lzo = ctypes.CDLL('liblzo2.so.2')


def lzo1x(src, size):
    dst = ctypes.create_string_buffer(size)
    n = ctypes.c_size_t(size)
    r = lzo.lzo1x_decompress_safe(src, ctypes.c_size_t(len(src)), dst, ctypes.byref(n), None)
    if r != 0 or n.value != size:
        raise ValueError('lzo1x error %d (%d of %d bytes)' % (r, n.value, size))
    return dst.raw


def summary(b):
    """Offsets of the fields the decompressor needs: (flags at, compression flags at, chunk table at)."""
    if struct.unpack_from('>I', b, 0)[0] != TAG:
        raise ValueError('not a big-endian UE3 package')
    o = 12 + 4 + struct.unpack_from('>i', b, 12)[0]          # tag, version, header size, FolderName
    flags_at = o
    o += 4 + 7 * 4 + 16                                        # flags, name/export/import tables, depends, GUID
    o += 4 + struct.unpack_from('>I', b, o)[0] * 12            # generations
    o += 8                                                     # engine version, cooker version
    return flags_at, o, o + 4


def unpack(src, dst):
    b = open(src, 'rb').read()
    flags_at, cf_at, table_at = summary(b)
    cf, count = struct.unpack_from('>II', b, cf_at)
    if count == 0:
        open(dst, 'wb').write(b)
        return len(b), 0
    if cf != COMPRESS_LZO:
        raise ValueError('compression flags %d' % cf)
    chunks = [struct.unpack_from('>IIII', b, table_at + 4 + 16 * i) for i in range(count)]
    table_end = table_at + 4 + 16 * count
    head = bytearray(b[:table_at]) + struct.pack('>I', 0) + b[table_end:chunks[0][2]]
    if len(head) != chunks[0][0]:
        raise ValueError('summary is %d bytes, first chunk at %d' % (len(head), chunks[0][0]))
    struct.pack_into('>I', head, flags_at, struct.unpack_from('>I', head, flags_at)[0] & ~PKG_STORE_COMPRESSED)
    struct.pack_into('>I', head, cf_at, 0)
    with open(dst, 'wb') as f:
        f.write(head)
        for uoff, usize, coff, csize in chunks:
            tag, bs, ctotal, utotal = struct.unpack_from('>IIII', b, coff)
            if tag != TAG or utotal != usize:
                raise ValueError('bad chunk at 0x%x' % coff)
            n = (usize + bs - 1) // bs
            p = coff + 16 + 8 * n
            if f.tell() != uoff:
                raise ValueError('chunk at %d, output at %d' % (uoff, f.tell()))
            for i in range(n):
                bc, bu = struct.unpack_from('>II', b, coff + 16 + 8 * i)
                f.write(lzo1x(b[p:p + bc], bu))
                p += bc
            if p != coff + csize:
                raise ValueError('chunk at 0x%x: blocks end at 0x%x, size says 0x%x' % (coff, p, coff + csize))
        return f.tell(), count


def demo():
    """Round trip on a made-up package: one chunk of two blocks, stored as LZO1X literal runs."""
    def lit(data):  # an LZO1X stream of literals only: first byte 17 + n (n <= 238), then the end marker
        return bytes([17 + len(data)]) + data + b'\x11\x00\x00'
    body = [b'A' * 200, b'B' * 100]
    name = struct.pack('>i', 5) + b'None\0'
    pre = struct.pack('>III', TAG, 0x290218, 0) + name + struct.pack('>I', PKG_STORE_COMPRESSED | 8) + bytes(44)
    pre += struct.pack('>I', 0) + struct.pack('>II', 0, 0) + struct.pack('>I', COMPRESS_LZO)
    blocks = [lit(x) for x in body]
    tail = struct.pack('>II', 0, 0)
    ulen = len(pre) + 4 + len(tail)
    hlen = len(pre) + 4 + 16 + len(tail)
    chunk = struct.pack('>IIII', TAG, 200, sum(map(len, blocks)), 300)
    chunk += b''.join(struct.pack('>II', len(c), len(u)) for c, u in zip(blocks, body)) + b''.join(blocks)
    pkg = pre + struct.pack('>I', 1) + struct.pack('>IIII', ulen, 300, hlen, len(chunk)) + tail + chunk
    import tempfile
    with tempfile.TemporaryDirectory() as t:
        open(os.path.join(t, 'a'), 'wb').write(pkg)
        unpack(os.path.join(t, 'a'), os.path.join(t, 'b'))
        out = open(os.path.join(t, 'b'), 'rb').read()
    assert out[ulen:] == b''.join(body) and len(out) == ulen + 300
    assert struct.unpack_from('>I', out, summary(out)[1] + 4)[0] == 0
    print('demo ok')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--game')
    ap.add_argument('--out')
    ap.add_argument('--demo', action='store_true')
    a = ap.parse_args()
    if a.demo or not a.game:
        return demo()
    src = os.path.join(a.game, 'TdGame', 'CookedXenon')
    os.makedirs(a.out, exist_ok=True)
    names = sorted(n for n in os.listdir(src) if n.lower().endswith('.xxx'))
    total = failed = 0
    for i, n in enumerate(names):
        try:
            size, _ = unpack(os.path.join(src, n), os.path.join(a.out, n))
            total += size
        except Exception as e:  # noqa: BLE001
            failed += 1
            print('%s: %s' % (n, e), file=sys.stderr)
        if i % 100 == 0:
            print('%d/%d %s' % (i, len(names), n), flush=True)
    print('me_unpack: %d packages, %d failed, %.2f GB in %s' % (len(names), failed, total / 1e9, a.out))


if __name__ == '__main__':
    main()
