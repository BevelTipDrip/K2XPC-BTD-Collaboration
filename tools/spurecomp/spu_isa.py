"""SPU instruction decoder, written from the SPU ISA v1.2 opcode tables."""
from collections import namedtuple

# form: field layout. name -> (form, opcode)
#   rr  op11 rb7 ra7 rt7      ri7 op11 i7 ra7 rt7     ri8 op10 i8 ra7 rt7
#   ri10 op8 i10 ra7 rt7      ri16 op9 i16 rt7        ri18 op7 i18 rt7
#   rrr op4 rt7 rb7 ra7 rc7
_RR = """stop 000 lnop 001 sync 002 dsync 003 mfspr 00c rdch 00d rchcnt 00f sf 040 or 041 bg 042
sfh 048 nor 049 absdb 053 rot 058 rotm 059 rotma 05a shl 05b roth 05c rothm 05d rotmah 05e shlh 05f
a 0c0 and 0c1 cg 0c2 ah 0c8 nand 0c9 avgb 0d3 mtspr 10c wrch 10d biz 128 binz 129 bihz 12a bihnz 12b
stopd 140 stqx 144 bi 1a8 bisl 1a9 iret 1aa bisled 1ab hbr 1ac gb 1b0 gbh 1b1 gbb 1b2 fsm 1b4 fsmh 1b5
fsmb 1b6 frest 1b8 frsqest 1b9 lqx 1c4 rotqbybi 1cc rotqmbybi 1cd shlqbybi 1cf cbx 1d4 chx 1d5 cwx 1d6
cdx 1d7 rotqbi 1d8 rotqmbi 1d9 shlqbi 1db rotqby 1dc rotqmby 1dd shlqby 1df orx 1f0 nop 201 cgt 240
xor 241 cgth 248 eqv 249 cgtb 250 sumb 253 hgt 258 clz 2a5 xswd 2a6 xshw 2ae cntb 2b4 xsbh 2b6 clgt 2c0
andc 2c1 fcgt 2c2 dfcgt 2c3 fa 2c4 fs 2c5 fm 2c6 clgth 2c8 orc 2c9 fcmgt 2ca dfcmgt 2cb dfa 2cc dfs 2cd
dfm 2ce clgtb 2d0 hlgt 2d8 addx 340 sfx 341 cgx 342 bgx 343 mpyhha 346 mpyhhau 34e dfma 35c dfms 35d
dfnms 35e dfnma 35f fscrrd 398 fesd 3b8 frds 3b9 fscrwr 3ba dftsv 3bf ceq 3c0 fceq 3c2 dfceq 3c3 mpy 3c4
mpyh 3c5 mpyhh 3c6 mpys 3c7 ceqh 3c8 fcmeq 3ca dfcmeq 3cb mpyu 3cc mpyhhu 3ce ceqb 3d0 fi 3d4 heq 3d8"""
_RI7 = """roti 078 rotmi 079 rotmai 07a shli 07b rothi 07c rothmi 07d rotmahi 07e shlhi 07f cbd 1f4 chd 1f5
cwd 1f6 cdd 1f7 rotqbii 1f8 rotqmbii 1f9 shlqbii 1fb rotqbyi 1fc rotqmbyi 1fd shlqbyi 1ff"""
_RI8 = "cflts 1d8 cfltu 1d9 csflt 1da cuflt 1db"
_RI10 = """ori 04 orhi 05 orbi 06 sfi 0c sfhi 0d andi 14 andhi 15 andbi 16 ai 1c ahi 1d stqd 24 lqd 34 xori 44
xorhi 45 xorbi 46 cgti 4c cgthi 4d cgtbi 4e hgti 4f clgti 5c clgthi 5d clgtbi 5e hlgti 5f mpyi 74 mpyui 75
ceqi 7c ceqhi 7d ceqbi 7e heqi 7f"""
_RI16 = """brz 040 stqa 041 brnz 042 brhz 044 brhnz 046 stqr 047 bra 060 lqa 061 brasl 062 br 064 fsmbi 065
brsl 066 lqr 067 il 081 ilhu 082 ilh 083 iohl 0c1"""
_RI18 = "hbra 08 hbrr 09 ila 21"
_RRR = "selb 8 shufb b mpya c fnms d fma e fms f"

def _tab(s, form):
    t = s.split()
    return {int(t[i + 1], 16): (t[i], form) for i in range(0, len(t), 2)}

T11 = {**_tab(_RR, 'rr'), **_tab(_RI7, 'ri7')}
T10, T8, T9, T7, T4 = (_tab(_RI8, 'ri8'), _tab(_RI10, 'ri10'), _tab(_RI16, 'ri16'),
                       _tab(_RI18, 'ri18'), _tab(_RRR, 'rrr'))
ALL = {n: f for T in (T11, T10, T8, T9, T7, T4) for (n, f) in T.values()}

Insn = namedtuple('Insn', 'pc word name form rt ra rb rc imm')

def _sx(v, bits):
    return v - (1 << bits) if v >> (bits - 1) & 1 else v

def decode(word, pc):
    """Returns an Insn, or None if the word is not a defined SPU instruction.
    Branch, lqr/stqr and hint immediates stay raw; use target()/mem_abs()."""
    rt, ra, rb = word & 127, word >> 7 & 127, word >> 14 & 127
    for T, sh in ((T4, 28), (T7, 25), (T8, 24), (T9, 23), (T10, 22), (T11, 21)):
        e = T.get(word >> sh)
        if not e:
            continue
        n, f = e
        if f == 'rrr':
            return Insn(pc, word, n, f, word >> 21 & 127, ra, rb, word & 127, 0)
        if f == 'ri18':
            return Insn(pc, word, n, f, rt, 0, 0, 0, word >> 7 & 0x3ffff)
        if f == 'ri16':
            return Insn(pc, word, n, f, rt, 0, 0, 0, word >> 7 & 0xffff)
        if f == 'ri10':
            return Insn(pc, word, n, f, rt, ra, 0, 0, _sx(word >> 14 & 0x3ff, 10))
        if f == 'ri8':
            return Insn(pc, word, n, f, rt, ra, 0, 0, word >> 14 & 0xff)
        if f == 'ri7':
            return Insn(pc, word, n, f, rt, ra, 0, 0, word >> 14 & 127)
        if n == 'stop':
            return Insn(pc, word, n, f, 0, 0, 0, 0, word & 0x3fff)
        return Insn(pc, word, n, f, rt, ra, rb, 0, 0)
    return None

def pcrel(i):
    return (i.pc + (_sx(i.imm, 16) << 2)) & 0x3ffff

def absaddr(i):
    return (i.imm << 2) & 0x3ffff

REL_BR = {'br', 'brsl', 'brz', 'brnz', 'brhz', 'brhnz'}
ABS_BR = {'bra', 'brasl'}
COND_BR = {'brz', 'brnz', 'brhz', 'brhnz'}
IND_COND = {'biz', 'binz', 'bihz', 'bihnz'}

def target(i):
    if i.name in REL_BR: return pcrel(i)
    if i.name in ABS_BR: return absaddr(i)
    return None

# ---- register use / def -------------------------------------------------
NO_EFFECT = {'lnop', 'nop', 'hbr', 'hbra', 'hbrr', 'sync', 'dsync', 'stop', 'stopd'}
RA_ONLY = {'bi', 'biz', 'binz', 'bihz', 'bihnz', 'bisl', 'bisled', 'gb', 'gbh', 'gbb', 'fsm', 'fsmh', 'fsmb',
           'frest', 'frsqest', 'orx', 'clz', 'xswd', 'xshw', 'cntb', 'xsbh', 'fesd', 'frds', 'fscrwr', 'iret'}
STORES = {'stqd', 'stqx', 'stqa', 'stqr'}
RT_READ = {'iohl', 'addx', 'sfx', 'cgx', 'bgx', 'mpyhha', 'mpyhhau', 'dfma', 'dfms', 'dfnms', 'dfnma'}
NO_DEF = STORES | COND_BR | IND_COND | NO_EFFECT | {'br', 'bra', 'bi', 'iret', 'wrch', 'mtspr', 'heq', 'heqi', 'hgt',
                                                   'hgti', 'hlgt', 'hlgti', 'fscrwr'}

def uses(i):
    n, f = i.name, i.form
    if n in NO_EFFECT: return ()
    if n in ('rdch', 'rchcnt', 'mfspr', 'fscrrd'): return ()
    if n in ('wrch', 'mtspr'): return (i.rt,)
    s = set()
    if f == 'rrr': s = {i.ra, i.rb, i.rc}
    elif f == 'rr': s = {i.ra} if n in RA_ONLY else {i.ra, i.rb}
    elif f in ('ri7', 'ri8', 'ri10'): s = {i.ra}
    if n in STORES or n in COND_BR or n in IND_COND or n in RT_READ: s.add(i.rt)
    return tuple(sorted(s))

def defs(i):
    return () if i.name in NO_DEF else (i.rt,)

def text(i):
    n, f = i.name, i.form
    t = target(i)
    if n == 'stop': return f"stop {i.imm:#x}"
    if n in ('lnop', 'nop', 'sync', 'dsync'): return n
    if n in ('rdch', 'rchcnt', 'wrch'): return f"{n} $ch{i.ra}, ${i.rt}"
    if t is not None: return f"{n} " + (f"{t:#x}" if n in ('br', 'bra') else f"${i.rt}, {t:#x}")
    if n in ('lqr', 'stqr'): return f"{n} ${i.rt}, {pcrel(i):#x}"
    if n in ('lqa', 'stqa'): return f"{n} ${i.rt}, {absaddr(i):#x}"
    if n in ('lqd', 'stqd'): return f"{n} ${i.rt}, {i.imm * 16}(${i.ra})"
    if n == 'bi': return f"bi ${i.ra}"
    if n in ('hbr', 'hbra', 'hbrr'): return n
    if f == 'rrr': return f"{n} ${i.rt}, ${i.ra}, ${i.rb}, ${i.rc}"
    if f == 'rr': return f"{n} ${i.rt}, ${i.ra}" + ("" if n in RA_ONLY else f", ${i.rb}")
    if f in ('ri16', 'ri18'): return f"{n} ${i.rt}, {i.imm:#x}"
    return f"{n} ${i.rt}, ${i.ra}, {i.imm}"
