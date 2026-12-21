#!/usr/bin/env python3
# Lines up a US function with a PAL address and prints where the masked code
# differs (lui/jal/low-half immediates ignored, as match_functions.py).
# Usage: diff_function.py us.z64 pal.z64 US_VRAM US_SIZE PAL_VRAM
import sys, struct, difflib
sys.path.insert(0, __file__.rsplit('/', 1)[0])
from common import rom_of, US_SEG, PAL_SEG, mask
us = open(sys.argv[1], 'rb').read(); pal = open(sys.argv[2], 'rb').read()
uv, usz, pv = int(sys.argv[3], 16), int(sys.argv[4], 16), int(sys.argv[5], 16)
n = usz // 4
U = struct.unpack('>%dI' % n, us[rom_of(US_SEG, uv):rom_of(US_SEG, uv) + 4 * n])
m = n + 64
P = struct.unpack('>%dI' % m, pal[rom_of(PAL_SEG, pv):rom_of(PAL_SEG, pv) + 4 * m])
sm = difflib.SequenceMatcher(None, [mask(x) for x in U], [mask(x) for x in P], autojunk=False)
for tag, i1, i2, j1, j2 in sm.get_opcodes():
    if tag == 'equal':
        print('  same %08X-%08X = PAL %08X (+%X)' % (uv + 4 * i1, uv + 4 * i2 - 4, pv + 4 * j1, (pv + 4 * j1) - (uv + 4 * i1)))
    else:
        print('  %s US %08X..%08X [%s] PAL %08X..%08X [%s]' % (tag, uv + 4 * i1, uv + 4 * i2, ' '.join('%08X' % x for x in U[i1:i2][:6]),
              pv + 4 * j1, pv + 4 * j2, ' '.join('%08X' % x for x in P[j1:j2][:6])))
