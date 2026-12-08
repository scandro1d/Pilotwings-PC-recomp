#!/usr/bin/env python3
"""findcmp.py ROM: find 'subtract a variable, then compare/add an immediate' sequences whose
constant looks like a screen-width bound (used to locate on-screen / spawn range checks)."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import recomp
data = open(sys.argv[1], 'rb').read()
rom = recomp.Rom(data)
ents = recomp.read_entries(os.path.join(os.path.dirname(__file__), '..', 'config', 'entries.txt'))
vec = lambda o: data[o] | (data[o + 1] << 8)
seeds = [(vec(o), m, x) for o in (0x7FEA, 0x7FEE) for m in (0, 1) for x in (0, 1)] + [(vec(0x7FFC), 1, 1)] + ents
blocks = recomp.trace(rom, seeds)
seen = set()
fmt = lambda j: '%06X %s %s $%s' % (j.addr, j.mn, j.mode, ''.join('%02X' % b for b in reversed(j.ops)))
for key in sorted(blocks):
    ins = blocks[key].insns
    for k, i in enumerate(ins):
        if i.mn != 'SBC' or i.mode in ('immm',) or i.addr in seen:
            continue
        for j in ins[k + 1:k + 5]:
            if j.mn in ('CMP', 'ADC') and j.mode == 'immm' and len(j.ops) == 2:
                v = recomp.operand(j)
                if 0x100 <= v <= 0x1c0 or 0xfe40 <= v <= 0xffe8 or 0x20 <= v <= 0x60:
                    seen.add(i.addr)
                    print(' | '.join(fmt(q) for q in ins[max(0, k - 2):k + 6]))
                    break
