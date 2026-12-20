"""Optional second opinion on model.py: runs the generated cases on QEMU's PPC64 core (needs the `unicorn` package).

usage: qemu_check.py <words.txt> [max cases per snippet] [seed]
Known differences, all of them deviations of QEMU from the ISA text:
  fmadds family   QEMU rounds to double first and then to single; the ISA asks for one rounding
  fnmadd, fnmsub  under directed rounding QEMU negates before rounding; the ISA rounds first
  fctiwz          QEMU returns 0x80000000 for large positive values; the ISA saturates to 0x7FFFFFFF
  vexptefp        wrong results (the game does not use it)
Anything else listed needs an explanation. 64-bit-only, FPSCR and lvlx-family instructions do not run in Unicorn.
"""
import collections
import struct
import sys

import unicorn as u
from unicorn import ppc_const as p

import gen
import model as m
from softfp import DP, SP, is_nan

CODE, SCR, WIN = 0x1000000, 0x200000, gen.WIN
ROOM = 0x1000000      # every case gets fresh code addresses, so nothing stale is ever executed
CLEAN = bytes(m.mem_init(WIN + i) for i in range(0x2000))
LOW = bytes(m.mem_init(i) for i in range(0x10000))
R0, F0, C0 = p.UC_PPC_REG_0, p.UC_PPC_REG_FPR0, p.UC_PPC_REG_CR0
LEN = 64 * 4


def asm(uc, at, ws):
    uc.mem_write(at, b''.join(struct.pack('>I', w) for w in ws))


def vregs(op):  # load or store every vector register, with r1 = SCR
    return sum(([14 << 26 | 2 << 21 | 16 * v, 31 << 26 | v << 21 | 1 << 16 | 2 << 11 | op << 1] for v in range(32)), [])


class Core:
    """Unicorn's 64-bit cores lack FP and AltiVec, its 32-bit 7457 has both: integer code runs on one, the rest on the other."""
    def __init__(c, bits):
        c.bits = bits
        c.uc = uc = u.Uc(u.UC_ARCH_PPC, (u.UC_MODE_PPC64 if bits == 64 else u.UC_MODE_PPC32) | u.UC_MODE_BIG_ENDIAN)
        uc.ctl_set_cpu_model(p.UC_CPU_PPC64_970_V2_2 if bits == 64 else p.UC_CPU_PPC32_7457_V1_2)
        for at, n in ((CODE, ROOM), (SCR, 0x10000), (WIN, 0x2000), (0, 0x10000), (0xFFFF0000, 0x10000)):
            uc.mem_map(at, n)
        uc.mem_write(0, LOW)
        uc.mem_write(0xFFFF0000, bytes(m.mem_init(0xFFFF0000 + i) for i in range(0x10000)))
        c.faults, c.at = [], CODE + 0x800
        uc.hook_add(u.UC_HOOK_INTR, lambda uc, n, d: c.faults.append(n))
        if bits == 32:
            uc.reg_write(p.UC_PPC_REG_MSR, 1 << 25 | 1 << 13)          # VEC, FP
        asm(uc, CODE, vregs(103))
        asm(uc, CODE + 0x200, [0x7C0103A6])
        asm(uc, CODE + 0x300, [0x7C0102A6])
        asm(uc, CODE + 0x400, vregs(231))

    def run(c, words, s):
        uc, mask = c.uc, (1 << c.bits) - 1
        uc.mem_write(WIN, CLEAN)
        for a, b in s.mem.items():
            uc.mem_write(a, bytes([b]))
        if c.bits == 32:
            uc.mem_write(SCR, b''.join(s.v))
            uc.reg_write(R0 + 1, SCR)
            uc.emu_start(CODE, CODE + LEN)
        # QEMU keeps SO, OV and CA outside the XER value Unicorn shows, so go through mtxer and mfxer
        uc.reg_write(R0, m.xer(s))
        uc.emu_start(CODE + 0x200, CODE + 0x204)
        for n in range(32):
            uc.reg_write(R0 + n, s.r[n] & mask)
            if c.bits == 32:
                uc.reg_write(F0 + n, s.f[n])
        for n in range(8):
            uc.reg_write(C0 + n, s.cr >> (28 - 4 * n) & 15)
        uc.reg_write(p.UC_PPC_REG_LR, s.lr & mask)
        uc.reg_write(p.UC_PPC_REG_CTR, s.ctr & mask)
        if c.bits == 32:
            uc.reg_write(p.UC_PPC_REG_FPSCR, s.fpscr)
        asm(uc, c.at, words)
        c.faults.clear()
        uc.emu_start(c.at, c.at + 4 * len(words))
        c.at += 4 * len(words) + 4
        if c.faults:
            return None
        g = gen.clone(s)
        g.bits = c.bits
        g.r = [uc.reg_read(R0 + n) & mask for n in range(32)]
        g.cr = sum(uc.reg_read(C0 + n) << (28 - 4 * n) for n in range(8))
        uc.emu_start(CODE + 0x300, CODE + 0x304)
        x = uc.reg_read(R0)
        g.so, g.ov, g.ca = x >> 31 & 1, x >> 30 & 1, x >> 29 & 1
        g.lr, g.ctr = uc.reg_read(p.UC_PPC_REG_LR) & mask, uc.reg_read(p.UC_PPC_REG_CTR) & mask
        g.win = bytes(uc.mem_read(WIN, 0x2000))
        if c.bits == 32:
            g.f = [uc.reg_read(F0 + n) for n in range(32)]
            uc.reg_write(R0 + 1, SCR)
            uc.emu_start(CODE + 0x400, CODE + 0x400 + LEN)
            d = bytes(uc.mem_read(SCR, 512))
            g.v = [d[16 * n:16 * n + 16] for n in range(32)]
        return g


CORES = [Core(64), Core(32)]
used, crashed = collections.Counter(), collections.Counter()


def execute(words, s):
    """None when QEMU cannot judge: the instruction is unknown to both cores, or Unicorn itself crashes on it"""
    names = {m.OPS[m.key(w)][0] for w in words}
    if names & set(crashed):
        return None
    order = (1, 0) if any(x.startswith(('st', 'dcbz')) for x in names) else (0, 1)     # stores are lost on Unicorn's 64-bit core
    for n, c in ((n, CORES[n]) for n in order):
        if c.at > CODE + ROOM - 0x200:
            c = CORES[n] = Core(c.bits)
        try:
            g = c.run(words, s)
        except OSError:
            CORES[n] = Core(c.bits)
            if len(names) == 1:
                crashed.update(names)
            return None
        if g:
            used[c.bits] += 1
            return g
    return None


def close(g, e, t, F):
    if g == e or is_nan(e, F) and is_nan(g, F):
        return True
    if t[0] not in ('rel', 'abs') or is_nan(g, F) or is_nan(e, F):
        return False
    x, y = (gen.struct.unpack('>d' if F is DP else '>f', struct.pack('>Q' if F is DP else '>I', v))[0] for v in (g, e))
    return abs(x - y) <= (abs(y) if t[0] == 'rel' else 1) * 2.0 ** -t[1]


def compare(g, e, s, i):
    # Unicorn's 64-bit core runs in 32-bit mode: CR and CA only say something when everything involved is a 32-bit number
    wide = g.bits == 64 and any(x != m.sx(x, 32) & m.M64 for x in (s.r[i.A], s.r[i.B], s.r[i.D], e.r[i.A], e.r[i.D]))
    for n in range(32):
        t = e.tol.get(('r', n), ('mask', m.M64))
        if (g.r[n] ^ e.r[n]) & t[1] & ((1 << g.bits) - 1):
            return f'r{n} qemu {g.r[n]:016X} model {e.r[n]:016X}'
        t = e.tol.get(('f', n), ('', 0))
        if (g.f[n] ^ e.f[n]) & t[1] if t[0] == 'mask' else not close(g.f[n], e.f[n], t, DP) if t[0] else g.f[n] != e.f[n]:
            return f'f{n} qemu {g.f[n]:016X} model {e.f[n]:016X}'
        t = e.tol.get(('v', n), ('', 0))
        if t[0] == 'bytes':
            bad = any(t[1] >> (15 - k) & 1 and g.v[n][k] != e.v[n][k] for k in range(16))
        elif t[0]:
            bad = not all(close(a, b, t, SP) for a, b in zip(m.el(g.v[n], 4), m.el(e.v[n], 4)))
        else:
            bad = g.v[n] != e.v[n]
        if bad:
            return f'v{n} qemu {g.v[n].hex()} model {e.v[n].hex()}'
    if not wide and (g.cr ^ e.cr) & e.tol.get(('cr', 0), ('', m.M32))[1]:
        return f'cr qemu {g.cr:08X} model {e.cr:08X}'
    if not wide and (g.ca, g.ov, g.so) != (e.ca, e.ov, e.so):
        return f'xer qemu {g.ca, g.ov, g.so} model {e.ca, e.ov, e.so}'
    if ((g.lr ^ e.lr) | (g.ctr ^ e.ctr)) & ((1 << g.bits) - 1):
        return f'lr/ctr qemu {g.lr:X} {g.ctr:X} model {e.lr:X} {e.ctr:X}'
    w = bytearray(CLEAN)
    for a, b in e.mem.items():
        if WIN <= a < WIN + 0x2000:
            w[a - WIN] = b
    if g.win != bytes(w):
        k = next(k for k in range(0x2000) if g.win[k] != w[k])
        return f'mem {WIN + k:X} qemu {g.win[k:k + 8].hex()} model {bytes(w[k:k + 8]).hex()}'
    return None


# no reservation across separate runs, host time, 32-byte cache lines, VRSAVE not writable here
SKIP = {'stwcx.', 'stdcx.', 'mftb', 'dcbz', 'mfspr', 'mtspr'}


def main():
    cap = int(sys.argv[2]) if len(sys.argv) > 2 else 8
    tried, skipped, bad, seen = collections.Counter(), collections.Counter(), collections.defaultdict(list), collections.Counter()

    def add_case(o, addr, words, s, base):
        m.NJ = 1
        e = gen.clone(s)
        e.mem, e.fpscr, e.res = dict(s.mem), s.fpscr, s.res
        m.run(e, words, addr)
        if len(words) > 1 or any(x < 0 for x in e.log) or m.OPS[m.key(words[0])][1] in ('br', 'nop') or m.form(words[0]).split()[0] in SKIP:
            return e
        seen[addr] += 1
        if seen[addr] > cap:
            return e
        f = m.form(words[0])
        g = execute(words, s)
        if g is None:
            skipped[f] += 1
            return e
        tried[f] += 1
        r = compare(g, e, s, m.I(words[0], 0))
        if r:
            i = m.I(words[0], 0)
            bad[f].append(('%08X RN=%d' % (words[0], s.fpscr & 3), r, ' '.join('%016X' % s.f[n] for n in (i.A, i.B, i.C)) if words[0] >> 26 in (59, 63) else ' '.join(s.v[n].hex() for n in (i.A, i.B, i.C))))
        return e
    gen.add_case = add_case
    gen.build(sys.argv[1], int(sys.argv[3]) if len(sys.argv) > 3 else 1)
    print(f'{sum(tried.values())} cases over {len(tried)} forms, run on the 64/32-bit core: {used[64]}/{used[32]}')
    print('not executed by QEMU:', ', '.join(f for f in sorted(skipped) if not tried[f]))
    for f, v in sorted(bad.items()):
        print(f'{f}: {len(v)} of {tried[f]}')
        for x in v[:3]:
            print('   ', *x)


if __name__ == '__main__':
    main()
