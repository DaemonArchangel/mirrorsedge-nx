#!/usr/bin/env python3
"""mirrorsedge-nx (2026-11-28): candidates for Renut's Direct3D hooks in Mirror's Edge (XDK 2.0.7645, D3D9LTCG), by
link order. The XDK's Direct3D library is linked in the same order in every game, so a function sits between its
neighbours' counterparts. Anchors (Katamari address -> Mirror's Edge address):
  - the render and sampler state tables (records {getter, setter, default}; Mirror's Edge's at 0x83090538, 101
    records, and 0x830909F8, 20), paired by index with the hooks' "render|sampler state N getter|setter" comments
    in app/src/renut_engine/gpu/d3d/hooks/state.cpp;
  - tools/renut_hook_map_me.txt's placed lines (`<Katamari sub> <ME address> <evidence>`).
For every other hook in tools/xdk_2.0.5632_renut_sigs.json it prints the Mirror's Edge functions between the
counterparts of its nearest anchored neighbours, with their instruction counts (Katamari's and Poker Smash's counts
beside them).
  python -I tools/me_d3d_window.py [--name SUBSTRING] [--all]
"""
import glob
import json
import os
import re
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BASE = 0x82000000
LO, HI = 0x827FE000, 0x82821300
DEF = re.compile(r'^DEFINE_REX_FUNC\((?:__imp__)?sub_([0-9A-F]{8})\) \{$')
INSN = re.compile(r'^\t// [a-z]')


def me_functions():
    out = {}
    for path in glob.glob(os.path.join(ROOT, 'app', 'generated', '*_recomp.*.cpp')):
        cur = None
        for line in open(path, encoding='utf-8', errors='replace'):
            m = DEF.match(line)
            if m:
                a = int(m.group(1), 16)
                cur = a if LO <= a < HI else None
                if cur is not None:
                    out[cur] = []
                continue
            if cur is None:
                continue
            if line.startswith('}'):
                cur = None
            elif INSN.match(line):
                out[cur].append(line[4:].strip())
    return out


def state_anchors(img):
    tables = {'render': (0x83090538, 101), 'sampler': (0x830909F8, 20)}
    rec = {}
    for kind, (addr, n) in tables.items():
        for i in range(n):
            g, s, _ = struct.unpack_from('>III', img, addr - BASE + 12 * i)
            rec[(kind, i, 'get')] = g
            rec[(kind, i, 'set')] = s
    pat = re.compile(r'BANJO_RENUT_HOOK\(sub_([0-9A-F]{8}),.*(render|sampler) state (\d+) (get|set)ter')
    anchors = {}
    for line in open(os.path.join(ROOT, 'app', 'src', 'renut_engine', 'gpu', 'd3d', 'hooks', 'state.cpp')):
        m = pat.search(line)
        if m:
            anchors[int(m.group(1), 16)] = (rec[(m.group(2), int(m.group(3)), m.group(4))], 'state table')
    return anchors


def hand_anchors():
    out = {}
    path = os.path.join(ROOT, 'tools', 'renut_hook_map_me.txt')
    if os.path.exists(path):
        for line in open(path):
            p = line.split(None, 2)
            if len(p) >= 2 and p[0].startswith('sub_') and p[1] != '-':
                out[int(p[0][4:], 16)] = (int(p[1], 16), 'hand')
    return out


def main():
    want = None
    if '--name' in sys.argv:
        want = sys.argv[sys.argv.index('--name') + 1]
    img = open(os.path.join(ROOT, 'out', 'renut_image.bin'), 'rb').read()
    fns = me_functions()
    order = sorted(fns)
    kat = json.load(open(os.path.join(ROOT, 'tools', 'xdk_2.0.5632_renut_sigs.json')))
    poker = json.load(open(os.path.join(ROOT, 'tools', 'xdk_2.0.6534_renut_sigs.json')))
    anchors = state_anchors(img)
    anchors.update(hand_anchors())
    akeys = sorted(anchors)
    print(f'# {len(fns)} functions in the D3D runtime, {len(anchors)} anchors')
    for name, e in sorted(kat.items(), key=lambda kv: int(kv[1]['address'], 16)):
        k = int(e['address'], 16)
        if want and want not in name:
            continue
        if k in anchors and '--all' not in sys.argv:
            continue
        before = [a for a in akeys if a < k]
        after = [a for a in akeys if a > k]
        lo = anchors[before[-1]][0] if before else LO
        hi = anchors[after[0]][0] if after else HI
        if lo > hi:
            lo, hi = hi, lo
        n = e['instructions']
        pn = poker.get(name, {}).get('instructions', '-')
        cands = [a for a in order if lo < a < hi]
        close = [a for a in cands if 0.6 * n - 2 <= len(fns[a]) <= 1.6 * n + 4]
        tag = f'anchored {anchors[k][0]:08X}' if k in anchors else ''
        print(f'{name} kat {k:08X} n={n} poker n={pn} window {lo:08X}-{hi:08X} ({len(cands)} fns) {tag}')
        print('    ' + ' '.join(f'{a:08X}:{len(fns[a])}' for a in close[:24]) + (' ...' if len(close) > 24 else ''))


if __name__ == '__main__':
    main()
