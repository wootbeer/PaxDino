#!/usr/bin/env python3
"""US -> PAL data addresses: xlate.py <work dir, e.g. tools/pal/data> ADDR... (hex).

Prints each address's PAL one by the runs in src/game/pal_addresses.inc, and
whether the matched code (addr_map.json) shows that same pair, a different
one, or nothing at that exact address (then the nearest pair below it).
"""
import json, os, sys

work = sys.argv[1]
pairs = {int(k, 16): int(v, 16) for k, v in json.load(open(os.path.join(work, 'addr_map.json')))['data'].items()}
runs = []
for line in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../src/game/pal_addresses.inc')):
    if line.startswith('{'):
        f, l, d = line.strip('{}, \n').split(',')
        runs.append((int(f.strip().rstrip('u'), 16), int(l.strip().rstrip('u'), 16), int(d)))
for a in sys.argv[2:]:
    v = int(a, 16)
    run = max((r for r in runs if r[0] <= v), default=None, key=lambda r: r[0])
    p = v + run[2] if run else None
    inside = run and v <= run[1]
    exact = pairs.get(v)
    below = max((k for k in pairs if k <= v), default=None)
    note = ('same in code' if exact == p else 'code says %08X' % exact) if exact is not None else \
           'nearest pair %08X->%08X (%+X)' % (below, pairs[below], pairs[below] - below)
    print('%08X -> %s  %s  %s' % (v, '%08X' % p if p else '?', 'in run' if inside else 'PAST RUN', note))
