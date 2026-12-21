# Shared by the PAL tools: both ROMs' code layout (docs/PAL.md) and the
# instruction mask that ignores absolute addresses.
import struct

US_SEG = [(0x00200400, 0x001000, 0x100000), (0x00400000, 0x164000, 0x51A50)]
PAL_SEG = [(0x00200400, 0x001000, 0x100000), (0x00400000, 0x0F0000, 0x52D20)]
MEMOPS = {0x20, 0x21, 0x23, 0x24, 0x25, 0x27, 0x28, 0x29, 0x2B, 0x31, 0x35, 0x37, 0x39, 0x3D, 0x3F, 0x22, 0x26, 0x2A, 0x2E}


def rom_of(segs, v):
    for sv, sr, sz in segs:
        if sv <= v < sv + sz:
            return sr + v - sv
    return None


def mask(w):
    op = w >> 26
    if op in (2, 3):
        return w & 0xFC000000
    if op == 0x0F:
        return w & 0xFFFF0000
    if (op in (9, 0x0D) or op in MEMOPS) and ((w >> 21) & 31) not in (29, 0):
        return w & 0xFFFF0000
    return w


def words(d, segs, v, n):
    r = rom_of(segs, v)
    return struct.unpack('>%dI' % n, d[r:r + 4 * n])
