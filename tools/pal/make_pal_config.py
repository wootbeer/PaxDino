#!/usr/bin/env python3
"""
The PAL ROM's N64Recomp setup, made from the US one (docs/PAL.md):

  syms/pal_functions.txt               the PAL functions, US names where matched
  TurokRWSyms/turokrw.pal.syms.toml    its symbol file
  turokrw.pal.toml                     turokrw.us.toml with every function, address and label moved
  src/game/pal_addresses.inc           the US -> PAL data address runs, for the C++ side
  src/game/pal_text_ids.inc            the US -> PAL menu text IDs, for the C++ side

Every PAL function is named <name>_pal so both versions link into one program, except
the ones the runtime provides (N64Recomp's reimplemented/ignored lists) or PaxDino
implements natively (turokrw.us.toml's `ignored`), which keep their names.

Usage: make_pal_config.py <us.z64> <pal.z64> [work dir, default tools/pal/data]
(the work dir holds match_functions.py / resolve.py / find_functions.py output:
 pal_resolved.txt, pal_functions_named.txt, addr_map.json)
"""
import difflib, json, re, struct, sys, os

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
us_rom, pal_rom = open(sys.argv[1], 'rb').read(), open(sys.argv[2], 'rb').read()
# The match results (tools/pal/data: made once by the tools above, from the two ROMs).
work = sys.argv[3] if len(sys.argv) > 3 else os.path.join(os.path.dirname(os.path.abspath(__file__)), 'data')

US_SEG = [(0x00200400, 0x001000, 0x100000), (0x00400000, 0x164000, 0x51A50)]
PAL_SEG = [(0x00200400, 0x001000, 0x100000), (0x00400000, 0x0F0000, 0x52D20)]
SECTIONS = [
    (".main", 0x001000, 0x00200400, 0x100000),
    (".main_kseg0", 0x001000, 0x80000400, 0x100000),
    (".ovl", 0x0F0000, 0x00400000, 0x52D20),
]


def rom_of(segs, v):
    for sv, sr, sz in segs:
        if sv <= v < sv + sz:
            return sr + v - sv
    return None


def word(d, segs, v):
    return struct.unpack('>I', d[rom_of(segs, v):rom_of(segs, v) + 4])[0]


# --- names -------------------------------------------------------------------
def name_set(var):
    src = open(os.path.join(ROOT, 'lib/N64ModernRuntime/N64Recomp/src/symbol_lists.cpp')).read()
    start = src.index('N64Recomp::%s' % var)
    body = src[start:src.index('};', start)]
    return set(re.findall(r'"([^"]+)"', body))


us_toml = open(os.path.join(ROOT, 'turokrw.us.toml')).read()
toml_ignored = set(re.findall(r'"([^"]+)"', us_toml[us_toml.index('ignored = ['):us_toml.index(']', us_toml.index('ignored = ['))]))
keep = name_set('reimplemented_funcs') | name_set('ignored_funcs') | toml_ignored


def pal_name(n):
    return n if n in keep else n + '_pal'


# --- functions ---------------------------------------------------------------
us_funcs = []
for line in open(os.path.join(ROOT, 'syms/functions.txt')):
    a, sz, n = line.split()[:3]
    us_funcs.append((int(a, 16), int(sz, 16), n))
pal_funcs = []
for line in open(os.path.join(work, 'pal_functions_named.txt')):
    a, sz, n = line.split()[:3]
    a, sz = int(a, 16), int(sz, 16)
    # A stray "addiu sp,sp,-N" left in front of a real prologue (PAL has one,
    # at 0x0043734C, dead code after the previous function's return): the
    # function starts at the second one, which is where the game calls it.
    w0, w1 = word(pal_rom, PAL_SEG, a), word(pal_rom, PAL_SEG, a + 4)
    if w0 >> 16 == 0x27BD and w0 & 0x8000 and w1 >> 16 == 0x27BD and w1 & 0x8000:
        a, sz = a + 4, sz - 4
        if n.startswith('palfunc_'):
            n = 'palfunc_%08X' % a
    pal_funcs.append((a, sz, n))
kind = {}
moved = {}
for line in open(os.path.join(work, 'pal_resolved.txt')):
    r = line.split()
    kind[r[2]] = r[3]
    if r[3] == 'MOVED':
        moved[r[2]] = int(r[4], 16)
us_by_name = {n: (a, sz) for a, sz, n in us_funcs}
# The toml's ignored functions must exist: the exception code isn't found by
# find_functions.py in PAL, but it sits at the same place, the same size.
_names = {n for a, sz, n in pal_funcs}
for n in sorted(toml_ignored - _names):
    if n in moved:
        a, sz = moved[n], us_by_name[n][1]
        if any(pa < a + sz and a < pa + psz for pa, psz, pn in pal_funcs):
            sys.exit('%s: 0x%08X overlaps a PAL function' % (n, a))
        pal_funcs.append((a, sz, n))
pal_funcs.sort()
# A function the game calls (found by its jal) that runs on into the next one
# instead of returning: the next one is the rest of its body (US functions.txt
# starts a function there). PAL's language change (0x004121E4: the strings in
# the chosen language, if a menu is up) is one; cut at 0x004121EC, it only
# loaded a value and returned, so the menus stayed in English.
def falls_through(a, sz):
    w = word(pal_rom, PAL_SEG, a + sz - 8)
    op = w >> 26
    return not ((op == 0 and w & 0x3F == 8) or op == 2 or (op == 4 and (w >> 16) & 0x3FF == 0))
merged = []
for a, sz, n in pal_funcs:
    if merged and merged[-1][2].startswith('palfunc_') and merged[-1][1] >= 8 \
            and merged[-1][0] + merged[-1][1] == a and falls_through(*merged[-1][:2]):
        pa, psz, pn = merged.pop()
        merged.append((pa, psz + sz, pn))
        continue
    merged.append((a, sz, n))
pal_funcs = merged
pal_by_name = {n: (a, sz) for a, sz, n in pal_funcs}


def us_func_at(v):
    for a, sz, n in us_funcs:
        if a <= v < a + sz:
            return a, sz, n
    return None


warnings = []


def aligned(us_start, us_size, pal_start):
    """US -> PAL offsets in the stretches a changed function still shares."""
    import difflib
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from common import words, mask
    n = us_size // 4
    U = [mask(x) for x in words(us_rom, US_SEG, us_start, n)]
    P = [mask(x) for x in words(pal_rom, PAL_SEG, pal_start, n + 128)]
    sm = difflib.SequenceMatcher(None, U, P, autojunk=False)
    out = {}
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        if tag == 'equal':
            for k in range(i2 - i1):
                out[4 * (i1 + k)] = 4 * (j1 + k)
    return out


def code_to_pal(v, why):
    f = us_func_at(v)
    if f is None:
        warnings.append('%s: 0x%08X is in no US function' % (why, v))
        return None
    name = f[2]
    if name not in pal_by_name:
        # Unnamed in PAL: the function find_functions.py found where it moved.
        mv = jal_map.get(f[0], moved.get(name))
        cand = [a for a, sz, n in pal_funcs if mv is not None and a == mv]
        if not cand:
            warnings.append('%s: 0x%08X (%s) has no PAL function' % (why, v, name))
            return None
        pal_start = cand[0]
        # Name it after the US function, so the toml's patches find it.
        for k, (a, sz, n) in enumerate(pal_funcs):
            if a == pal_start and n.startswith('palfunc_'):
                pal_funcs[k] = (a, sz, name)
                pal_by_name[name] = (a, sz)
    else:
        pal_start = pal_by_name[name][0]
    if kind.get(name) in ('EXACT', 'POS'):
        return pal_start + (v - f[0])
    off = aligned(f[0], f[1], pal_start).get(v - f[0])
    if off is None:
        warnings.append('%s: 0x%08X is in a part of %s that changed in PAL: check by hand' % (why, v, name))
        return None
    return pal_start + off


# --- data --------------------------------------------------------------------
amap = json.load(open(os.path.join(work, 'addr_map.json')))
# Where the PAL code calls each US call target (for functions that moved).
jal_map = {int(k, 16): int(v, 16) for k, v in amap['jal'].items()}
pairs = sorted((int(k, 16), int(v, 16)) for k, v in amap['data'].items() if 0x80000000 <= int(k, 16) < 0x80400000)
runs = []
for x, y in pairs:
    d = y - x
    if runs and runs[-1][2] == d:
        runs[-1][1] = x
        runs[-1][3] += 1
    else:
        runs.append([x, x, d, 1])
# Keep runs seen at least 3 times; an address takes the run it's in, or the
# nearest one before it.
runs = [r for r in runs if r[3] >= 3]


def data_to_pal(v, why):
    best = None
    for r in runs:
        if r[0] <= v:
            best = r
    if best is None:
        warnings.append('%s: data 0x%08X before any known run' % (why, v))
        return v
    if v > best[1]:
        warnings.append('%s: data 0x%08X past the run %08X-%08X (%+X): check by hand' % (why, v, best[0], best[1], best[2]))
    return v + best[2]


# --- toml --------------------------------------------------------------------
# Patches checked by hand (docs/PAL.md), by (US function, US address).
# PAL's menu text IDs are 4 higher than the US ones from 0x14B / 0x3B8 on.
# (US function, US address): (PAL address or None to translate it, value, comment)
OVERRIDE = {
    ('func_004288E0', 0x00428910): (None, 0x2630014F, 'addiu $s0, $s1, 0x14F'),
    ('func_004288E0', 0x00428914): (None, 0x1620000A, 'bnez $s1, 0x00429418 (else fall into the 0x14D case)'),
    ('func_0042144C', 0x004214C8): (None, 0x08108690, 'j 0x00421A40'),
    ('func_0042144C', 0x00421594): (0x00421A4C, 0x260503BC, 'addiu $a1, $s0, 0x3BC'),
}
# PAL has one weapon switch function where the US has three alike
# (func_0022FD8C, func_0022FEE4, func_002325DC): func_0022FD8C's hook covers it.
# PAL already has 1.1's co-op Frag Tag fix (func_0022804C returns "not
# reached" for a limit of 0), so the hook that does the same for 1.0 isn't needed.
DROP = {('func_0022FEE4', 0x0022FF14), ('func_002325DC', 0x0023260C),
        ('func_0022804C', 0x0022804C)}
lines = us_toml.split('\n')
res = []
cur_func = None
block_at = 0
skip = False
value_override = None
for i, line in enumerate(lines):
    if line.startswith('[['):
        skip = False
        block_at = len(res)
    if skip:
        if line.strip() == '' or line.startswith('#'):
            skip = False
        else:
            continue
    m = re.match(r'^(func) = "([^"]+)"(.*)$', line)
    if m:
        cur_func = m.group(2)
        line = 'func = "%s"%s' % (pal_name(m.group(2)) if m.group(2) != 'recomp_entrypoint' else m.group(2), m.group(3))
    m = re.match(r'^(vram|before_vram) = (0x[0-9A-Fa-f]+)(.*)$', line)
    if m:
        v = int(m.group(2), 16)
        if (cur_func, v) in DROP:
            del res[block_at:]
            # and the block's own comment, unless it's shared with the block before
            k = len(res)
            while k > 0 and res[k - 1].startswith('#'):
                k -= 1
            if k == 0 or res[k - 1].strip() == '':
                del res[k:]
            skip = True
            continue
        o = OVERRIDE.get((cur_func, v))
        value_override = o[1:] if o else None
        p = o[0] if o and o[0] is not None else code_to_pal(v, 'line %d (%s)' % (i + 1, cur_func))
        if p is not None and m.group(1) == 'vram' and cur_func != 'recomp_entrypoint':
            if (word(us_rom, US_SEG, v) & 0xFC000000) != (word(pal_rom, PAL_SEG, p) & 0xFC000000):
                warnings.append('line %d: the instruction at 0x%08X differs in PAL (0x%08X)' % (i + 1, v, p))
        line = '%s = 0x%08X%s' % (m.group(1), p if p is not None else v, m.group(3))
    m = re.match(r'^value = (0x[0-9A-Fa-f]+)(.*)$', line)
    if m:
        w = int(m.group(1), 16)
        rest = m.group(2)
        if value_override is not None:
            (w, c), value_override = value_override, None
            rest = '  # ' + c
        elif (w >> 26) in (2, 3):
            t = (w & 0x3FFFFFF) << 2
            p = code_to_pal(t, 'line %d jump' % (i + 1))
            if p is not None:
                w = (w & 0xFC000000) | ((p >> 2) & 0x3FFFFFF)
                rest = re.sub(r'0x00[24][0-9A-Fa-f]{5}', '0x%08X' % p, rest)
        line = 'value = 0x%08X%s' % (w, rest)
    if line.startswith('text = '):
        def sub(mm):
            s = mm.group(0)
            if s.startswith('L_'):
                p = code_to_pal(int(s[2:], 16), 'line %d label' % (i + 1))
                return 'L_%08X' % p if p is not None else s
            if s.startswith('func_') or (s.startswith('trw_') and s in us_by_name):
                return pal_name(s)
            if s.startswith('trw_'):
                return s  # PaxDino's own helpers
            v = int(s, 16)
            if 0x80000000 <= v < 0x80400000:
                return '0x%08X' % data_to_pal(v, 'line %d' % (i + 1))
            if 0x00200000 <= v < 0x00500000:
                p = code_to_pal(v, 'line %d' % (i + 1))
                return '0x%08X' % p if p is not None else s
            return s
        line = re.sub(r'L_[0-9A-F]{8}|func_[0-9A-F]{8}|trw_[A-Za-z0-9_]+|0x[0-9A-Fa-f]{8}', sub, line)
    res.append(line)
txt = '\n'.join(res)
txt = txt.replace('output_func_path = "RecompiledFuncs"', 'output_func_path = "RecompiledFuncsPal"')
txt = txt.replace('rom_file_path = "turokrw.us.z64"', 'rom_file_path = "turokrw.pal.z64"')
txt = txt.replace('symbols_file_path = "TurokRWSyms/turokrw.us.syms.toml"', 'symbols_file_path = "TurokRWSyms/turokrw.pal.syms.toml"')
# stubs: their names
s0 = txt.index('stubs = [')
s1 = txt.index(']', s0)
txt = txt[:s0] + re.sub(r'"([^"]+)"', lambda mm: '"%s"' % pal_name(mm.group(1)), txt[s0:s1]) + txt[s1:]
# PAL-only patches.
txt += '''
# PAL only. The game hangs at boot (a jump to itself) unless the TV type at
# 0x80000300 says PAL. The runtime's display runs at 60 Hz and the TV type
# says NTSC, so the check is skipped and the game takes its NTSC paths
# everywhere, the 60 Hz timing (0x800C5714, not 50.0) among them: the same
# speed as the US ROM.
[[patches.instruction]]
func = "func_00291334_pal"
vram = 0x002915C8
value = 0x10000003  # b 0x002915D8 (was beqz $v0, the TV type 0)
'''
header = ('# GENERATED by tools/pal/make_pal_config.py from turokrw.us.toml for the PAL ROM\n'
          '# (Europe, NRWX; docs/PAL.md). Edit turokrw.us.toml and regenerate.\n')
open(os.path.join(ROOT, 'turokrw.pal.toml'), 'w').write(header + txt)

# --- syms --------------------------------------------------------------------
with open(os.path.join(ROOT, 'syms/pal_functions.txt'), 'w') as f:
    for a, sz, n in pal_funcs:
        f.write('0x%08X 0x%X %s\n' % (a, sz, n))
out = ['# Turok: Rage Wars (Europe) symbol file for N64Recomp.',
       '# Generated by tools/pal/make_pal_config.py; do not edit by hand.', '']
for sname, rom, vram, size in SECTIONS:
    out += ['[[section]]', 'name = "%s"' % sname, 'rom = 0x%06X' % rom, 'vram = 0x%08X' % vram,
            'size = 0x%X' % size, '', 'functions = [']
    if sname != '.main_kseg0':
        for a, sz, n in pal_funcs:
            if vram <= a < vram + size:
                out.append('    { name = "%s", vram = 0x%08X, size = 0x%X },' % (pal_name(n), a, sz))
    out += [']', '']
open(os.path.join(ROOT, 'TurokRWSyms/turokrw.pal.syms.toml'), 'w').write('\n'.join(out))

# --- C++ data runs -------------------------------------------------------------
with open(os.path.join(ROOT, 'src/game/pal_addresses.inc'), 'w') as f:
    f.write('// GENERATED by tools/pal/make_pal_config.py: US -> PAL data address runs\n'
            '// (first US address, last US address seen, shift). See src/game/game_version.cpp.\n')
    for r in runs:
        f.write('{ 0x%08Xu, 0x%08Xu, %d },\n' % (r[0], r[1], r[2]))

# --- C++ menu text IDs -----------------------------------------------------------
# A menu text's ID (a text widget's +0x34) is its place in the game's string
# list: the strings one after another, their count in the word before the
# first ("RESUME"). PAL's has strings the US one doesn't (Language, more
# Controller Pak messages), so the IDs after them are higher; matched by the
# strings themselves (upper case: the US has some in mixed case).
def menu_strings(rom):
    p = rom.find(b'RESUME\x00')
    count = struct.unpack('>I', rom[p - 4:p])[0]
    return [x.upper() for x in rom[p:].split(b'\x00', count)[:count]]


us_strings, pal_strings = menu_strings(us_rom), menu_strings(pal_rom)
text_ids = [-1] * len(us_strings)
for a, b, n in difflib.SequenceMatcher(None, us_strings, pal_strings, autojunk=False).get_matching_blocks():
    for k in range(n):
        text_ids[a + k] = b + k
with open(os.path.join(ROOT, 'src/game/pal_text_ids.inc'), 'w') as f:
    f.write('// GENERATED by tools/pal/make_pal_config.py: each US menu text ID\'s PAL one\n'
            '// (-1: none). See src/game/game_version.cpp.\n')
    for i in range(0, len(text_ids), 16):
        f.write(' '.join('%d,' % t for t in text_ids[i:i + 16]) + '\n')

print('%d PAL functions, %d data runs, %d of %d menu texts' % (len(pal_funcs), len(runs), sum(t >= 0 for t in text_ids), len(text_ids)))
for w in warnings:
    print('WARNING', w)
