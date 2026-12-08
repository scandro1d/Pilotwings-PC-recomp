#!/usr/bin/env python3
"""Tiny 65816 disassembler for investigation: dis.py ROM ADDR COUNT [m x]"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from recomp import Rom, decode, operand, next_pc
rom = Rom(open(sys.argv[1], 'rb').read())
a = int(sys.argv[2], 16); n = int(sys.argv[3])
m = int(sys.argv[4]) if len(sys.argv) > 4 else 1
x = int(sys.argv[5]) if len(sys.argv) > 5 else 1
for _ in range(n):
    i = decode(rom, a, m, x)
    if not i: break
    print('%06X  %-3s %-5s $%s   ; m%d x%d' % (a, i.mn, i.mode, ''.join('%02X' % b for b in reversed(i.ops)), m, x))
    if i.mn == 'REP':
        v = operand(i); m = 0 if v & 0x20 else m; x = 0 if v & 0x10 else x
    if i.mn == 'SEP':
        v = operand(i); m = 1 if v & 0x20 else m; x = 1 if v & 0x10 else x
    a = next_pc(i)
