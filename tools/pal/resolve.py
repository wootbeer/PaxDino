#!/usr/bin/env python3
# Settles match_functions.py's output into one US -> PAL vram per function:
# EXACT as matched; AMBIG, TINY, PREFIX and NONE by position, the vram shift
# of the nearest exact neighbour before (or after) it, when the masked code
# there is the same (POS), or when only the code differs (MOVED: a changed
# function, at the place it should be). Anything else is left out (GONE).
# Usage: resolve.py us.z64 pal.z64 map.txt out.txt
import sys, struct

sys.path.insert(0, __file__.rsplit('/', 1)[0])

us = open(sys.argv[1], 'rb').read()
pal = open(sys.argv[2], 'rb').read()
rows = [l.split() for l in open(sys.argv[3])]

US_SEG = [(0x00200400, 0x001000, 0x100000), (0x00400000, 0x164000, 0x51A50)]
PAL_SEG = [(0x00200400, 0x001000, 0x100000), (0x00400000, 0x0F0000, 0x52D20)]
MEMOPS = {0x20, 0x21, 0x23, 0x24, 0x25, 0x27, 0x28, 0x29, 0x2B, 0x31, 0x35, 0x37, 0x39, 0x3D, 0x3F, 0x22, 0x26, 0x2A, 0x2E}


def rom_of(segs, v):
    for sv, sr, sz in segs:
        if sv <= v < sv + sz:
            return sr + v - sv
    return None


def vram_of_pal_rom(r, seg_hint):
    sv, sr, sz = PAL_SEG[seg_hint]
    return sv + r - sr


def mask(w):
    op = w >> 26
    if op in (2, 3):
        return w & 0xFC000000
    if op == 0x0F:
        return w & 0xFFFF0000
    if (op in (9, 0x0D) or op in MEMOPS) and ((w >> 21) & 31) not in (29, 0):
        return w & 0xFFFF0000
    return w


def masked(d, r, n):
    return [mask(x) for x in struct.unpack('>%dI' % n, d[r:r + 4 * n])]


funcs = []
for r in rows:
    v, size, name, kind = int(r[0], 16), int(r[1], 16), r[2], r[3]
    seg = 0 if v < 0x00400000 else 1
    pal_v = None
    if kind == 'EXACT':
        pal_v = vram_of_pal_rom(int(r[4], 16), seg)
    funcs.append([v, size, name, kind, seg, pal_v, r[4].split(',') if len(r) > 4 and kind == 'AMBIG' else []])


def neighbour_shift(i, step):
    j = i + step
    while 0 <= j < len(funcs) and funcs[j][4] == funcs[i][4]:
        if funcs[j][5] is not None and funcs[j][3] in ('EXACT', 'POS'):
            return funcs[j][5] - funcs[j][0]
        j += step
    return None


for _ in range(3):
    for i, f in enumerate(funcs):
        v, size, name, kind, seg, pal_v, cands = f
        if pal_v is not None:
            continue
        n = max(size // 4, 1)
        ur = rom_of(US_SEG, v)
        want = masked(us, ur, n)
        for step in (-1, 1):
            sh = neighbour_shift(i, step)
            if sh is None:
                continue
            pv = v + sh
            pr = rom_of(PAL_SEG, pv)
            if pr is None:
                continue
            if masked(pal, pr, n) == want:
                f[5], f[3] = pv, 'POS'
                break
        if f[5] is None and kind == 'AMBIG':
            sh = neighbour_shift(i, -1) or neighbour_shift(i, 1)
            if sh is not None:
                best = min(cands, key=lambda c: abs(vram_of_pal_rom(int(c, 16), seg) - v - sh))
                f[5], f[3] = vram_of_pal_rom(int(best, 16), seg), 'POS'

# Changed functions: where the neighbours put them, if that's between the
# neighbours' PAL positions.
for i, f in enumerate(funcs):
    if f[5] is not None:
        continue
    sh = neighbour_shift(i, -1)
    shn = neighbour_shift(i, 1)
    if sh is not None:
        f[5], f[3] = f[0] + sh, 'MOVED'
    elif shn is not None:
        f[5], f[3] = f[0] + shn, 'MOVED'
    else:
        f[3] = 'GONE'

with open(sys.argv[4], 'w') as out:
    for v, size, name, kind, seg, pal_v, _ in funcs:
        out.write('%08X %X %s %s %s\n' % (v, size, name, kind, '%08X' % pal_v if pal_v is not None else '-'))
import collections
print(collections.Counter(f[3] for f in funcs))
