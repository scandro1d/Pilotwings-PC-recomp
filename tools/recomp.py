#!/usr/bin/env python3
"""
65816 static recompiler for SNES LoROM games (written for Pilotwings (USA)).

Reads the ROM, traces code from the interrupt vectors (plus extra entry points
found at runtime), tracking the M/X register-width flags, and writes every
basic block out as a C function. The runtime keys blocks by (bank, pc, m, x);
anything not recompiled falls back to the interpreter and gets logged so it can
be added on the next run.

usage: recomp.py ROM OUTDIR [--entries FILE ...] [--blocks-per-file N]
"""
import argparse, os, sys, hashlib

# ---------------------------------------------------------------- opcode table
OPS = """
00 BRK sig   01 ORA idx  02 COP sig   03 ORA sr   04 TSB dp   05 ORA dp   06 ASL dp   07 ORA idl
08 PHP imp   09 ORA immm 0A ASL acc   0B PHD imp  0C TSB abs  0D ORA abs  0E ASL abs  0F ORA abl
10 BPL rel   11 ORA idy  12 ORA idp   13 ORA isy  14 TRB dp   15 ORA dpx  16 ASL dpx  17 ORA ily
18 CLC imp   19 ORA aby  1A INC acc   1B TCS imp  1C TRB abs  1D ORA abx  1E ASL abx  1F ORA alx
20 JSR abs   21 AND idx  22 JSL abl   23 AND sr   24 BIT dp   25 AND dp   26 ROL dp   27 AND idl
28 PLP imp   29 AND immm 2A ROL acc   2B PLD imp  2C BIT abs  2D AND abs  2E ROL abs  2F AND abl
30 BMI rel   31 AND idy  32 AND idp   33 AND isy  34 BIT dpx  35 AND dpx  36 ROL dpx  37 AND ily
38 SEC imp   39 AND aby  3A DEC acc   3B TSC imp  3C BIT abx  3D AND abx  3E ROL abx  3F AND alx
40 RTI imp   41 EOR idx  42 WDM sig   43 EOR sr   44 MVP bm   45 EOR dp   46 LSR dp   47 EOR idl
48 PHA imp   49 EOR immm 4A LSR acc   4B PHK imp  4C JMP abs  4D EOR abs  4E LSR abs  4F EOR abl
50 BVC rel   51 EOR idy  52 EOR idp   53 EOR isy  54 MVN bm   55 EOR dpx  56 LSR dpx  57 EOR ily
58 CLI imp   59 EOR aby  5A PHY imp   5B TCD imp  5C JML abl  5D EOR abx  5E LSR abx  5F EOR alx
60 RTS imp   61 ADC idx  62 PER rell  63 ADC sr   64 STZ dp   65 ADC dp   66 ROR dp   67 ADC idl
68 PLA imp   69 ADC immm 6A ROR acc   6B RTL imp  6C JMP ind  6D ADC abs  6E ROR abs  6F ADC abl
70 BVS rel   71 ADC idy  72 ADC idp   73 ADC isy  74 STZ dpx  75 ADC dpx  76 ROR dpx  77 ADC ily
78 SEI imp   79 ADC aby  7A PLY imp   7B TDC imp  7C JMP iax  7D ADC abx  7E ROR abx  7F ADC alx
80 BRA rel   81 STA idx  82 BRL rell  83 STA sr   84 STY dp   85 STA dp   86 STX dp   87 STA idl
88 DEY imp   89 BIT immm 8A TXA imp   8B PHB imp  8C STY abs  8D STA abs  8E STX abs  8F STA abl
90 BCC rel   91 STA idy  92 STA idp   93 STA isy  94 STY dpx  95 STA dpx  96 STX dpy  97 STA ily
98 TYA imp   99 STA aby  9A TXS imp   9B TXY imp  9C STZ abs  9D STA abx  9E STZ abx  9F STA alx
A0 LDY immx  A1 LDA idx  A2 LDX immx  A3 LDA sr   A4 LDY dp   A5 LDA dp   A6 LDX dp   A7 LDA idl
A8 TAY imp   A9 LDA immm AA TAX imp   AB PLB imp  AC LDY abs  AD LDA abs  AE LDX abs  AF LDA abl
B0 BCS rel   B1 LDA idy  B2 LDA idp   B3 LDA isy  B4 LDY dpx  B5 LDA dpx  B6 LDX dpy  B7 LDA ily
B8 CLV imp   B9 LDA aby  BA TSX imp   BB TYX imp  BC LDY abx  BD LDA abx  BE LDX aby  BF LDA alx
C0 CPY immx  C1 CMP idx  C2 REP imm8  C3 CMP sr   C4 CPY dp   C5 CMP dp   C6 DEC dp   C7 CMP idl
C8 INY imp   C9 CMP immm CA DEX imp   CB WAI imp  CC CPY abs  CD CMP abs  CE DEC abs  CF CMP abl
D0 BNE rel   D1 CMP idy  D2 CMP idp   D3 CMP isy  D4 PEI dp   D5 CMP dpx  D6 DEC dpx  D7 CMP ily
D8 CLD imp   D9 CMP aby  DA PHX imp   DB STP imp  DC JML ial  DD CMP abx  DE DEC abx  DF CMP alx
E0 CPX immx  E1 SBC idx  E2 SEP imm8  E3 SBC sr   E4 CPX dp   E5 SBC dp   E6 INC dp   E7 SBC idl
E8 INX imp   E9 SBC immm EA NOP imp   EB XBA imp  EC CPX abs  ED SBC abs  EE INC abs  EF SBC abl
F0 BEQ rel   F1 SBC idy  F2 SBC idp   F3 SBC isy  F4 PEA imm16 F5 SBC dpx F6 INC dpx  F7 SBC ily
F8 SED imp   F9 SBC aby  FA PLX imp   FB XCE imp  FC JSR iax  FD SBC abx  FE INC abx  FF SBC alx
"""
OPTAB = {}
_t = OPS.split()
for i in range(0, len(_t), 3):
    OPTAB[int(_t[i], 16)] = (_t[i + 1], _t[i + 2])
assert len(OPTAB) == 256

# operand byte counts for each addressing mode (immm/immx depend on flags)
MODE_LEN = {
    'imp': 0, 'acc': 0, 'imm8': 1, 'sig': 1, 'imm16': 2, 'dp': 1, 'dpx': 1, 'dpy': 1,
    'idp': 1, 'idx': 1, 'idy': 1, 'idl': 1, 'ily': 1, 'sr': 1, 'isy': 1,
    'abs': 2, 'abx': 2, 'aby': 2, 'abl': 3, 'alx': 3, 'rel': 1, 'rell': 2,
    'ind': 2, 'iax': 2, 'ial': 2, 'bm': 2,
}
MODE_CYC = {
    'imp': 2, 'acc': 2, 'imm8': 3, 'sig': 7, 'imm16': 5, 'immm': 2, 'immx': 2,
    'dp': 3, 'dpx': 4, 'dpy': 4, 'idp': 5, 'idx': 6, 'idy': 5, 'idl': 6, 'ily': 6,
    'sr': 4, 'isy': 7, 'abs': 4, 'abx': 4, 'aby': 4, 'abl': 5, 'alx': 5,
    'rel': 2, 'rell': 4, 'ind': 5, 'iax': 6, 'ial': 6, 'bm': 7,
}
IMP_CYC = {'PHA': 3, 'PHX': 3, 'PHY': 3, 'PHB': 3, 'PHK': 3, 'PHD': 4, 'PHP': 3,
           'PLA': 4, 'PLX': 4, 'PLY': 4, 'PLB': 4, 'PLD': 5, 'PLP': 4,
           'RTS': 6, 'RTL': 6, 'RTI': 7, 'XBA': 3, 'WAI': 3, 'STP': 3}

MEM_M = {'ORA', 'AND', 'EOR', 'ADC', 'SBC', 'CMP', 'BIT', 'LDA'}
MEM_X = {'LDX', 'LDY', 'CPX', 'CPY'}
STORE = {'STA': 'm', 'STZ': 'm', 'STX': 'x', 'STY': 'x'}
RMW = {'ASL', 'LSR', 'ROL', 'ROR', 'INC', 'DEC', 'TSB', 'TRB'}
BRANCH = {'BPL': '!C->n', 'BMI': 'C->n', 'BVC': '!C->v', 'BVS': 'C->v',
          'BCC': '!C->c', 'BCS': 'C->c', 'BNE': '!C->z', 'BEQ': 'C->z'}

MAX_BLOCK_INSNS = 256


class Rom:
    def __init__(self, data):
        self.data = data
        self.size = len(data)

    def is_code_addr(self, a):
        bank, off = a >> 16, a & 0xffff
        if bank in (0x7e, 0x7f):
            return False
        if (bank & 0x40) == 0 and off < 0x8000:
            return False  # RAM / IO in system banks
        if (bank & 0x7f) >= 0x40 and off < 0x8000:
            return False  # keep to the plain LoROM halves
        return True

    def off(self, a):
        return ((((a >> 16) & 0x7f) << 15) | (a & 0x7fff)) % self.size

    def b(self, a):
        return self.data[self.off(a)]


class Insn:
    __slots__ = ('addr', 'op', 'mn', 'mode', 'ops', 'len', 'm', 'x')


def decode(rom, a, m, x):
    """Decode one instruction at 24-bit address a (with flags m, x). Returns Insn or None."""
    if not rom.is_code_addr(a):
        return None
    op = rom.b(a)
    mn, mode = OPTAB[op]
    if mode == 'immm':
        n = 1 if m else 2
    elif mode == 'immx':
        n = 1 if x else 2
    else:
        n = MODE_LEN[mode]
    if (a & 0xffff) + n > 0xffff:
        return None
    ops = [rom.b(a + 1 + i) for i in range(n)]
    i = Insn()
    i.addr, i.op, i.mn, i.mode, i.ops, i.len, i.m, i.x = a, op, mn, mode, ops, 1 + n, m, x
    return i


def operand(i):
    v = 0
    for k, b in enumerate(i.ops):
        v |= b << (8 * k)
    return v


def next_pc(i):
    return (i.addr & 0xff0000) | ((i.addr + i.len) & 0xffff)


# ---------------------------------------------------------------- tracing
class Block:
    def __init__(self, addr, m, x):
        self.addr, self.m, self.x = addr, m, x
        self.insns = []
        self.succ = []  # (addr, m, x)


def build_block(rom, addr, m, x):
    blk = Block(addr, m, x)
    a = addr
    while True:
        i = decode(rom, a, m, x)
        if i is None:
            # undecodable (ran off the ROM): end the block with an exit to this pc
            blk.tail_pc = a
            break
        blk.insns.append(i)
        mn = i.mn
        bank = a & 0xff0000
        nxt = next_pc(i)
        if mn in BRANCH:
            t = bank | ((nxt + (operand(i) ^ 0x80) - 0x80) & 0xffff)
            blk.succ += [(t, m, x), (nxt, m, x)]
            break
        if mn in ('BRA', 'BRL'):
            rel = operand(i)
            rel = (rel ^ 0x80) - 0x80 if mn == 'BRA' else (rel ^ 0x8000) - 0x8000
            blk.succ.append((bank | ((nxt + rel) & 0xffff), m, x))
            break
        if mn == 'JMP' and i.mode == 'abs':
            blk.succ.append((bank | operand(i), m, x))
            break
        if mn == 'JML' and i.mode == 'abl':
            blk.succ.append((operand(i), m, x))
            break
        if mn == 'JSR' and i.mode == 'abs':
            blk.succ += [(bank | operand(i), m, x), (nxt, m, x)]
            break
        if mn == 'JSL':
            blk.succ += [(operand(i), m, x), (nxt, m, x)]
            break
        if (mn == 'JMP' and i.mode == 'iax') or (mn == 'JSR' and i.mode == 'iax'):
            # jump table heuristic: words in the program bank that look like code pointers
            base = operand(i)
            for k in range(128):
                p = bank | ((base + 2 * k) & 0xffff)
                if not rom.is_code_addr(p):
                    break
                w = rom.b(p) | (rom.b(bank | ((p + 1) & 0xffff)) << 8)
                if w < 0x8000:
                    break
                blk.succ.append((bank | w, m, x))
            if mn == 'JSR':
                blk.succ.append((nxt, m, x))
            break
        if mn in ('JMP', 'JML', 'RTS', 'RTL', 'RTI', 'STP', 'XCE', 'PLP', 'BRK', 'COP', 'MVN', 'MVP', 'WAI'):
            if mn in ('XCE', 'PLP', 'MVN', 'MVP', 'WAI'):
                # flags after XCE/PLP are only known at runtime; still guess "unchanged"
                blk.succ.append((nxt, m, x))
            break
        if mn == 'REP':
            v = operand(i)
            if v & 0x20: m = 0
            if v & 0x10: x = 0
        elif mn == 'SEP':
            v = operand(i)
            if v & 0x20: m = 1
            if v & 0x10: x = 1
        a = nxt
        if len(blk.insns) >= MAX_BLOCK_INSNS:
            blk.tail_pc = a
            blk.succ.append((a, m, x))
            break
    blk.end_m, blk.end_x = m, x
    return blk


def trace(rom, entries):
    blocks = {}
    work = list(entries)
    while work:
        key = work.pop()
        if key in blocks:
            continue
        a, m, x = key
        if not rom.is_code_addr(a):
            continue
        blk = build_block(rom, a, m, x)
        if not blk.insns:
            continue
        blocks[key] = blk
        for s in blk.succ:
            if s not in blocks and rom.is_code_addr(s[0]):
                work.append(s)
    return blocks


# ---------------------------------------------------------------- code generation
def h(v, n=2):
    return '0x%0*X' % (n, v)


def ea_code(i):
    """Returns C statements computing ea (low address) and eh (high address)."""
    mode, v = i.mode, operand(i)
    if mode == 'dp':
        return 'ea = (uint16_t)(C->dp + %s); eh = (uint16_t)(ea + 1);' % h(v)
    if mode == 'dpx':
        return 'ea = (uint16_t)(C->dp + %s + C->x); eh = (uint16_t)(ea + 1);' % h(v)
    if mode == 'dpy':
        return 'ea = (uint16_t)(C->dp + %s + C->y); eh = (uint16_t)(ea + 1);' % h(v)
    if mode == 'idp':
        return ('ea = (uint16_t)(C->dp + %s); ea = ((uint32_t)C->db << 16) + R16(ea, (uint16_t)(ea + 1)); '
                'eh = (ea + 1) & 0xffffff;') % h(v)
    if mode == 'idx':
        return ('ea = (uint16_t)(C->dp + %s + C->x); ea = ((uint32_t)C->db << 16) + R16(ea, (uint16_t)(ea + 1)); '
                'eh = (ea + 1) & 0xffffff;') % h(v)
    if mode == 'idy':
        return ('ea = (uint16_t)(C->dp + %s); ea = (((uint32_t)C->db << 16) + R16(ea, (uint16_t)(ea + 1)) + C->y) & 0xffffff; '
                'eh = (ea + 1) & 0xffffff;') % h(v)
    if mode == 'idl':
        return ('ea = (uint16_t)(C->dp + %s); ea = R16(ea, (uint16_t)(ea + 1)) | ((uint32_t)R8((uint16_t)(ea + 2)) << 16); '
                'eh = (ea + 1) & 0xffffff;') % h(v)
    if mode == 'ily':
        return ('ea = (uint16_t)(C->dp + %s); ea = ((R16(ea, (uint16_t)(ea + 1)) | ((uint32_t)R8((uint16_t)(ea + 2)) << 16)) + C->y) & 0xffffff; '
                'eh = (ea + 1) & 0xffffff;') % h(v)
    if mode == 'sr':
        return 'ea = (uint16_t)(C->sp + %s); eh = (uint16_t)(ea + 1);' % h(v)
    if mode == 'isy':
        return ('ea = (uint16_t)(C->sp + %s); ea = (((uint32_t)C->db << 16) + R16(ea, (uint16_t)(ea + 1)) + C->y) & 0xffffff; '
                'eh = (ea + 1) & 0xffffff;') % h(v)
    if mode == 'abs':
        return 'ea = ((uint32_t)C->db << 16) + %s; eh = (ea + 1) & 0xffffff;' % h(v, 4)
    if mode == 'abx':
        return 'ea = (((uint32_t)C->db << 16) + %s + C->x) & 0xffffff; eh = (ea + 1) & 0xffffff;' % h(v, 4)
    if mode == 'aby':
        return 'ea = (((uint32_t)C->db << 16) + %s + C->y) & 0xffffff; eh = (ea + 1) & 0xffffff;' % h(v, 4)
    if mode == 'abl':
        return 'ea = %s; eh = (ea + 1) & 0xffffff;' % h(v, 6)
    if mode == 'alx':
        return 'ea = (%s + C->x) & 0xffffff; eh = (ea + 1) & 0xffffff;' % h(v, 6)
    raise ValueError(mode)


def cycles(i):
    mn, mode = i.mn, i.mode
    c = IMP_CYC.get(mn, MODE_CYC.get(mode, 2)) if mode == 'imp' else MODE_CYC.get(mode, 2)
    if mn in RMW and mode != 'acc':
        c += 2
    if mn in MEM_M or mn in ('STA', 'STZ') or (mn in RMW and mode != 'acc'):
        if not i.m:
            c += 1 if mn not in RMW else 2
    if mn in MEM_X or mn in ('STX', 'STY'):
        if not i.x:
            c += 1
    if mn in ('JSR',): c = 6 if mode == 'abs' else 8
    if mn == 'JSL': c = 8
    if mn == 'JMP' and mode == 'abs': c = 3
    if mn == 'JML' and mode == 'abl': c = 4
    if mn == 'PEI': c = 6
    if mn == 'PER': c = 6
    if mn in ('BRK', 'COP'): c = 8
    return c


def exit_to(pc24, cur_k):
    s = ''
    if (pc24 >> 16) != cur_k:
        s += 'C->k = %s; ' % h(pc24 >> 16)
    return s + 'C->pc = %s; return;' % h(pc24 & 0xffff, 4)


IMM_OVERRIDES = {}  # 24-bit address (bank & 0x7f) -> C expression added to the immediate
PRE_HOOKS = {}      # 24-bit address (bank & 0x7f) -> C statement run before the instruction


def load_overrides(path):
    if not os.path.exists(path):
        return
    for line in open(path):
        line = line.split('#')[0].strip()
        if line:
            a, expr = line.split(None, 1)
            expr = expr.strip()
            if expr.startswith('!'):
                PRE_HOOKS[int(a, 16) & 0x7fffff] = expr[1:].strip()
            else:
                IMM_OVERRIDES[int(a, 16) & 0x7fffff] = expr


def gen_insn(i, k, out):
    """Append C lines for instruction i (program bank k). Returns True if it ended the block."""
    mn, mode, v = i.mn, i.mode, operand(i)
    m, x = i.m, i.x
    nxt = next_pc(i)
    E = lambda s: out.append('  ' + s)
    E('CYC(%d);' % cycles(i))

    # ---------- immediate / memory ALU ops
    if mn in MEM_M or mn in MEM_X:
        wide = not (m if mn in MEM_M else x)
        if mode in ('immm', 'immx'):
            val = h(v, 4 if wide else 2)
            ov = IMM_OVERRIDES.get(i.addr & 0x7fffff)
            if ov:
                val = '(%s)(%s + (%s))' % ('uint16_t' if wide else 'uint8_t', val, ov)
        else:
            E(ea_code(i))
            val = 'R16(ea, eh)' if wide else 'R8(ea)'
        w = '16' if wide else '8'
        if mn == 'LDA':
            E('LDA%s(%s);' % (w, val))
        elif mn == 'LDX':
            E('C->x = %s; ZN%s(C->x);' % (val, w))
        elif mn == 'LDY':
            E('C->y = %s; ZN%s(C->y);' % (val, w))
        elif mn in ('ORA', 'AND', 'EOR'):
            E('%s%s(%s);' % (mn, w, val))
        elif mn in ('ADC', 'SBC'):
            E('%s%s(%s);' % (mn, w, val))
        elif mn == 'CMP':
            E('CMP%s(C->a, %s);' % (w, val))
        elif mn == 'CPX':
            E('CMP%s(C->x, %s);' % (w, val))
        elif mn == 'CPY':
            E('CMP%s(C->y, %s);' % (w, val))
        elif mn == 'BIT':
            if mode == 'immm':
                E('BITIMM%s(%s);' % (w, val))
            else:
                E('BIT%s(%s);' % (w, val))
        return False

    if mn in STORE:
        wide = not (m if STORE[mn] == 'm' else x)
        src = {'STA': 'C->a', 'STZ': '0', 'STX': 'C->x', 'STY': 'C->y'}[mn]
        E(ea_code(i))
        E(('W16(ea, eh, %s);' if wide else 'W8(ea, (uint8_t)(%s));') % src)
        return False

    if mn in RMW:
        if mode == 'acc':
            if mn in ('INC', 'DEC'):
                d = '+ 1' if mn == 'INC' else '- 1'
                if m:
                    E('C->a = (C->a & 0xff00) | (uint8_t)(C->a %s); ZN8(C->a);' % d)
                else:
                    E('C->a = (uint16_t)(C->a %s); ZN16(C->a);' % d)
            else:
                w = '8' if m else '16'
                if m:
                    E('C->a = (C->a & 0xff00) | %s%s((uint8_t)C->a);' % (mn, w))
                else:
                    E('C->a = %s%s(C->a);' % (mn, w))
            return False
        E(ea_code(i))
        if m:
            E('{ uint8_t t = R8(ea); t = %s8(t); W8(ea, t); }' % mn)
        else:
            E('{ uint16_t t = R16(ea, eh); t = %s16(t); W16(ea, eh, t); }' % mn)
        return False

    # ---------- branches / jumps
    if mn in BRANCH:
        t = (nxt & 0xff0000) | ((nxt + (v ^ 0x80) - 0x80) & 0xffff)
        E('if (%s) { CYC(1); %s }' % (BRANCH[mn], exit_to(t, k)))
        E(exit_to(nxt, k))
        return True
    if mn == 'BRA':
        E(exit_to((nxt & 0xff0000) | ((nxt + (v ^ 0x80) - 0x80) & 0xffff), k))
        return True
    if mn == 'BRL':
        E(exit_to((nxt & 0xff0000) | ((nxt + (v ^ 0x8000) - 0x8000) & 0xffff), k))
        return True
    if mn == 'PER':
        E('PUSH16(%s);' % h((nxt + v) & 0xffff, 4))
        return False
    if mn == 'JMP':
        if mode == 'abs':
            E(exit_to((k << 16) | v, k))
        elif mode == 'ind':
            E('C->pc = R16(%s, %s); return;' % (h(v, 4), h((v + 1) & 0xffff, 4)))
        elif mode == 'iax':
            E('ea = %s | (uint16_t)(%s + C->x); C->pc = R16(ea, %s | (uint16_t)(%s + C->x + 1)); return;'
              % (h(k << 16, 6), h(v, 4), h(k << 16, 6), h(v, 4)))
        return True
    if mn == 'JML':
        if mode == 'abl':
            E(exit_to(v, k))
        else:  # ial
            E('C->pc = R16(%s, %s); C->k = R8(%s); return;' % (h(v, 4), h((v + 1) & 0xffff, 4), h((v + 2) & 0xffff, 4)))
        return True
    if mn == 'JSR':
        ret = (nxt - 1) & 0xffff
        if mode == 'abs':
            E('PUSH16(%s);' % h(ret, 4))
            E(exit_to((k << 16) | v, k))
        else:
            E('PUSH16(%s);' % h(ret, 4))
            E('ea = %s | (uint16_t)(%s + C->x); C->pc = R16(ea, %s | (uint16_t)(%s + C->x + 1)); return;'
              % (h(k << 16, 6), h(v, 4), h(k << 16, 6), h(v, 4)))
        return True
    if mn == 'JSL':
        E('PUSH8(%s); PUSH16(%s);' % (h(k), h((nxt - 1) & 0xffff, 4)))
        E(exit_to(v, k))
        return True
    if mn == 'RTS':
        E('C->pc = (uint16_t)(PULL16() + 1); return;')
        return True
    if mn == 'RTL':
        E('C->pc = (uint16_t)(PULL16() + 1); C->k = PULL8(); return;')
        return True
    if mn == 'RTI':
        E('SETP(PULL8()); C->pc = PULL16(); C->k = PULL8(); return;')
        return True
    if mn in ('BRK', 'COP'):
        vec = 0xFFE6 if mn == 'BRK' else 0xFFE4
        E('PUSH8(C->k); PUSH16(%s); PUSH8(GETP()); C->i = true; C->d = false; C->k = 0;' % h(nxt & 0xffff, 4))
        E('C->pc = R16(%s, %s); return;' % (h(vec, 4), h(vec + 1, 4)))
        return True
    if mn in ('MVN', 'MVP'):
        dst, src = i.ops[0], i.ops[1]
        d = '+' if mn == 'MVN' else '-'
        E('C->db = %s;' % h(dst))
        E('do { W8(((uint32_t)%s << 16) | C->y, R8(((uint32_t)%s << 16) | C->x)); C->a--; '
          'C->x = (uint16_t)(C->x %s 1); C->y = (uint16_t)(C->y %s 1); if (C->xf) { C->x &= 0xff; C->y &= 0xff; } CYC(7); } '
          'while (C->a != 0xffff);' % (h(dst), h(src), d, d))
        E(exit_to(nxt, k))
        return True
    if mn == 'WAI':
        E('C->waiting = true; %s' % exit_to(nxt, k))
        return True
    if mn == 'STP':
        E('C->stopped = true; %s' % exit_to(nxt, k))
        return True
    if mn == 'XCE':
        E('{ bool t = C->c; C->c = C->e; C->e = t; if (C->e) { C->mf = C->xf = true; C->x &= 0xff; C->y &= 0xff; C->sp = (C->sp & 0xff) | 0x100; } }')
        E(exit_to(nxt, k))
        return True
    if mn == 'PLP':
        E('SETP(PULL8());')
        E(exit_to(nxt, k))
        return True

    # ---------- implied / stack / flags
    simple = {
        'CLC': 'C->c = false;', 'SEC': 'C->c = true;', 'CLI': 'C->i = false;', 'SEI': 'C->i = true;',
        'CLD': 'C->d = false;', 'SED': 'C->d = true;', 'CLV': 'C->v = false;', 'NOP': '', 'WDM': '',
        'TCS': 'C->sp = C->a;', 'TSC': 'C->a = C->sp; ZN16(C->a);',
        'TCD': 'C->dp = C->a; ZN16(C->dp);', 'TDC': 'C->a = C->dp; ZN16(C->a);',
        'XBA': 'C->a = (uint16_t)((C->a >> 8) | (C->a << 8)); ZN8(C->a);',
        'PHB': 'PUSH8(C->db);', 'PHK': 'PUSH8(C->k);', 'PHD': 'PUSH16(C->dp);', 'PHP': 'PUSH8(GETP());',
        'PLB': 'C->db = PULL8(); ZN8(C->db);', 'PLD': 'C->dp = PULL16(); ZN16(C->dp);',
        'TXS': 'C->sp = C->x;',
    }
    if mn in simple:
        if simple[mn]:
            E(simple[mn])
        return False
    if mn == 'PEA':
        E('PUSH16(%s);' % h(v, 4))
        return False
    if mn == 'PEI':
        E('ea = (uint16_t)(C->dp + %s); PUSH16(R16(ea, (uint16_t)(ea + 1)));' % h(v))
        return False
    if mn in ('REP', 'SEP'):
        E('SETP(GETP() %s);' % (('& ~' + h(v)) if mn == 'REP' else ('| ' + h(v))))
        return False
    if mn == 'PHA':
        E('PUSH8((uint8_t)C->a);' if m else 'PUSH16(C->a);')
        return False
    if mn in ('PHX', 'PHY'):
        r = 'C->x' if mn == 'PHX' else 'C->y'
        E(('PUSH8((uint8_t)%s);' if x else 'PUSH16(%s);') % r)
        return False
    if mn == 'PLA':
        E('C->a = (C->a & 0xff00) | PULL8(); ZN8(C->a);' if m else 'C->a = PULL16(); ZN16(C->a);')
        return False
    if mn in ('PLX', 'PLY'):
        r = 'C->x' if mn == 'PLX' else 'C->y'
        E(('%s = PULL8(); ZN8(%s);' if x else '%s = PULL16(); ZN16(%s);') % (r, r))
        return False
    if mn in ('INX', 'INY', 'DEX', 'DEY'):
        r = 'C->x' if mn[2] == 'X' else 'C->y'
        d = '+ 1' if mn[0] == 'I' else '- 1'
        if x:
            E('%s = (uint8_t)(%s %s); ZN8(%s);' % (r, r, d, r))
        else:
            E('%s = (uint16_t)(%s %s); ZN16(%s);' % (r, r, d, r))
        return False
    if mn in ('TAX', 'TAY'):
        r = 'C->x' if mn == 'TAX' else 'C->y'
        E(('%s = C->a & 0xff; ZN8(%s);' if x else '%s = C->a; ZN16(%s);') % (r, r))
        return False
    if mn in ('TXA', 'TYA'):
        r = 'C->x' if mn == 'TXA' else 'C->y'
        E(('C->a = (C->a & 0xff00) | (%s & 0xff); ZN8(C->a);' if m else 'C->a = %s; ZN16(C->a);') % r)
        return False
    if mn == 'TXY':
        E('C->y = C->x; ZN8(C->y);' if x else 'C->y = C->x; ZN16(C->y);')
        return False
    if mn == 'TYX':
        E('C->x = C->y; ZN8(C->x);' if x else 'C->x = C->y; ZN16(C->x);')
        return False
    if mn == 'TSX':
        E('C->x = C->sp & 0xff; ZN8(C->x);' if x else 'C->x = C->sp; ZN16(C->x);')
        return False
    raise ValueError('unhandled %s %s' % (mn, mode))


def disasm(i):
    v = operand(i)
    return '%06X %s %s' % (i.addr, i.mn, ' '.join('%02X' % b for b in i.ops))


def fname(key):
    a, m, x = key
    return 'b_%06X_%d' % (a, m * 2 + x)


def gen_block(blk):
    out = ['void %s(void) {' % fname((blk.addr, blk.m, blk.x)), '  uint32_t ea, eh; (void)ea; (void)eh;']
    k = blk.addr >> 16
    ended = False
    for i in blk.insns:
        out.append('  // ' + disasm(i))
        hook = PRE_HOOKS.get(i.addr & 0x7fffff)
        if hook:
            out.append('  ' + hook + '  // config/imm_overrides.txt')
        if gen_insn(i, k, out):
            ended = True
            break
    if not ended:
        tail = getattr(blk, 'tail_pc', None)
        if tail is None:
            last = blk.insns[-1]
            tail = next_pc(last)
        out.append('  ' + exit_to(tail, k))
    out.append('}')
    return '\n'.join(out) + '\n'


def read_entries(path):
    ents = []
    if not path or not os.path.exists(path):
        return ents
    for line in open(path):
        line = line.split('#')[0].strip()
        if not line:
            continue
        p = line.replace(',', ' ').split()
        a = int(p[0], 16)
        mx = int(p[1]) if len(p) > 1 else 3
        ents.append((a, (mx >> 1) & 1, mx & 1))
    return ents


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('rom')
    ap.add_argument('outdir')
    ap.add_argument('--entries', action='append', default=[])
    ap.add_argument('--blocks-per-file', type=int, default=2500)
    ap.add_argument('--save-entries', help='write the union of all --entries files here (sorted, deduplicated)')
    ap.add_argument('--overrides', help='immediate-operand override file (see config/imm_overrides.txt)')
    args = ap.parse_args()
    if args.overrides:
        load_overrides(args.overrides)

    data = open(args.rom, 'rb').read()
    if len(data) % 0x8000 == 512:
        data = data[512:]  # copier header
    rom = Rom(data)
    sha1 = hashlib.sha1(data).hexdigest()

    vec = lambda o: data[o] | (data[o + 1] << 8)
    # native vectors at $FFE4.. ($7FE4 in a LoROM file); emulation reset at $FFFC
    entries = []
    for o in (0x7FE4, 0x7FE6, 0x7FEA, 0x7FEE):
        w = vec(o)
        if w >= 0x8000:
            entries.append((w, 1, 1))  # interrupts enter with m/x as they were; seed 8-bit
            entries += [(w, 0, 0), (w, 1, 0), (w, 0, 1)]
    entries.append((vec(0x7FFC), 1, 1))
    extra = set()
    for p in args.entries:
        extra.update(read_entries(p))
    entries += sorted(extra)
    if args.save_entries:
        with open(args.save_entries, 'w', newline='\n') as f:
            f.write('# code entry points found at runtime: 24-bit address, m*2+x\n')
            for a, m, x in sorted(extra):
                f.write('%06X %d\n' % (a, m * 2 + x))

    blocks = trace(rom, entries)
    keys = sorted(blocks)
    os.makedirs(args.outdir, exist_ok=True)
    for f in os.listdir(args.outdir):
        if f.startswith('pw_gen_') and f.endswith('.c'):
            os.remove(os.path.join(args.outdir, f))

    hdr = '// generated by tools/recomp.py from ROM sha1 %s - do not edit\n#include "recomp_rt.h"\n\n' % sha1
    nfiles = 0
    for start in range(0, len(keys), args.blocks_per_file):
        chunk = keys[start:start + args.blocks_per_file]
        with open(os.path.join(args.outdir, 'pw_gen_%03d.c' % nfiles), 'w', newline='\n') as f:
            f.write(hdr)
            for key in chunk:
                f.write(gen_block(blocks[key]))
                f.write('\n')
        nfiles += 1

    with open(os.path.join(args.outdir, 'pw_table.c'), 'w', newline='\n') as f:
        f.write(hdr)
        for key in keys:
            f.write('void %s(void);\n' % fname(key))
        f.write('\nconst RecompEntry g_recomp_table[] = {\n')
        for key in keys:
            a, m, x = key
            b = blocks[key]
            f.write('  {0x%08X, %d, %s},\n' % ((a << 2) | (m << 1) | x, len(b.insns), fname(key)))
        f.write('};\nconst int g_recomp_count = %d;\nconst char g_recomp_rom_sha1[] = "%s";\n' % (len(keys), sha1))

    ninsn = sum(len(b.insns) for b in blocks.values())
    print('recomp: %d blocks, %d instructions, %d files -> %s' % (len(keys), ninsn, nfiles, args.outdir))


if __name__ == '__main__':
    main()
