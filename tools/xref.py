#!/usr/bin/env python3
"""xref.py ROM ADDR16 [ADDR16...]: list recompiled-code instructions that access the given
absolute/direct addresses, with the following instructions for context."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import recomp
data = open(sys.argv[1], 'rb').read()
rom = recomp.Rom(data)
targets = {int(t, 16) for t in sys.argv[2:]}
ents = recomp.read_entries(os.path.join(os.path.dirname(__file__), '..', 'config', 'entries.txt'))
vec = lambda o: data[o] | (data[o + 1] << 8)
seeds = [(vec(o), m, x) for o in (0x7FEA, 0x7FEE) for m in (0, 1) for x in (0, 1)] + [(vec(0x7FFC), 1, 1)] + ents
blocks = recomp.trace(rom, seeds)
seen = set()
for key in sorted(blocks):
    ins = blocks[key].insns
    for k, i in enumerate(ins):
        if i.mode in ('abs', 'abx', 'aby', 'dp', 'dpx') and recomp.operand(i) in targets and i.addr not in seen:
            seen.add(i.addr)
            ctx = ins[max(0, k - 2):k + 6]
            print(' | '.join('%06X %s %s $%s' % (j.addr, j.mn, j.mode, ''.join('%02X' % b for b in reversed(j.ops))) for j in ctx))
