#!/usr/bin/env python3
# Pairs each US function (syms/functions.txt) with the PAL ROM's code by instruction
# pattern, ignoring absolute addresses (lui/j/jal immediates and low halves used with a
# base other than $sp). PAL: main code ROM 0x1000 (as US), second block ROM 0xF0000.
# Usage: match_functions.py us.z64 pal.z64 syms/functions.txt out.txt
import sys, struct, collections

us = open(sys.argv[1], 'rb').read()
pal = open(sys.argv[2], 'rb').read()
funcs = []
for line in open(sys.argv[3]):
    a, sz, name = line.split()[:3]
    funcs.append((int(a, 16), int(sz, 16), name))

US_SECTIONS = [(0x00200400, 0x001000, 0x100000), (0x00400000, 0x164000, 0x51A50)]

def us_rom(vram):
    for v, r, s in US_SECTIONS:
        if v <= vram < v + s:
            return r + vram - v
    return None

MEMOPS = {0x20, 0x21, 0x23, 0x24, 0x25, 0x27, 0x28, 0x29, 0x2B, 0x31, 0x35, 0x37, 0x39, 0x3D, 0x3F, 0x22, 0x26, 0x2A, 0x2E}

def mask(w):
    op = w >> 26
    if op in (2, 3):              # j / jal
        return w & 0xFC000000
    if op == 0x0F:                # lui
        return w & 0xFFFF0000
    rs = (w >> 21) & 31
    if op in (9, 0x0D) or op in MEMOPS:
        if rs not in (29, 0):     # not sp, not zero
            return w & 0xFFFF0000
    return w

def words(d, start, n):
    return [mask(x) for x in struct.unpack('>%dI' % n, d[start:start + 4 * n])]

PAL_LO, PAL_HI = 0x1000, 0xF0000 + 0x52D20
palw = words(pal, PAL_LO, (PAL_HI - PAL_LO) // 4)
K = 6
index = collections.defaultdict(list)
for i in range(len(palw) - K):
    index[tuple(palw[i:i + K])].append(i)

out = open(sys.argv[4], 'w')
stats = collections.Counter()
for vram, size, name in funcs:
    r = us_rom(vram)
    n = size // 4
    if r is None or n < 1:
        stats['nosection'] += 1
        continue
    uw = words(us, r, n)
    if n < K:
        stats['tiny'] += 1
        out.write('%08X %X %s TINY\n' % (vram, size, name))
        continue
    cands = [i for i in index.get(tuple(uw[:K]), []) if palw[i:i + n] == uw]
    if len(cands) == 1:
        stats['exact'] += 1
        out.write('%08X %X %s EXACT %06X\n' % (vram, size, name, PAL_LO + 4 * cands[0]))
    elif len(cands) > 1:
        stats['ambiguous'] += 1
        out.write('%08X %X %s AMBIG %s\n' % (vram, size, name, ','.join('%06X' % (PAL_LO + 4 * c) for c in cands[:4])))
    else:
        # prefix match: same start, different body
        pre = index.get(tuple(uw[:K]), [])
        stats['changed' if pre else 'missing'] += 1
        out.write('%08X %X %s %s %s\n' % (vram, size, name, 'PREFIX' if pre else 'NONE', ','.join('%06X' % (PAL_LO + 4 * c) for c in pre[:4])))
print(dict(stats))
