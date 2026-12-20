"""Builds the differential test: instruction snippets, input states and the results the model expects.

usage: gen.py <words.txt> <outdir> [seed]
words.txt comes from `ppurecomp --words`; writes snippets.txt (input of `ppurecomp --snippets`) and cases.bin (input of the harness).
"""
import collections
import os
import random
import struct
import sys

import model as m
from model import M32, M64, sx
from softfp import DP, SP, double_to_single, f_mul, f_round, single_to_double

WIN = 0x30000000                          # guest memory window, 8 KB
RECORDERS = [0x7F00000 + 4 * k for k in range(16)]   # indirect branch targets the harness provides
KINDS = ('r', 'f', 'v', 'cr', 'xer', 'lr', 'ctr', 'fpscr', 'vrsave', 'mem', 'log', 'res')
CMP = {None: 0, 'mask': 1, 'nan': 2, 'rel': 3, 'abs': 4, 'bytes': 5}

rnd = random.Random(1)

# ------------------------------------------------------------------ operand pools
EDGE64 = [0, 1, 2, 3, 31, 32, 33, 63, 64, 65, 127, 128, 0x7FFF, 0x8000, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFFFFFE, M32,
          M32 + 1, M32 + 2, 1 << 62, (1 << 63) - 1, 1 << 63, (1 << 63) + 1, M64, M64 - 1, M64 - 31, 0xFFFFFFFF80000000, 0xFFFFFFFF7FFFFFFF,
          0xAAAAAAAAAAAAAAAA, 0x5555555555555555, 0x0123456789ABCDEF]


def g64():
    k = rnd.randrange(8)
    if k < 3:
        return rnd.choice(EDGE64)
    if k == 3:
        return rnd.randrange(130)
    if k == 4:
        return sx(rnd.getrandbits(32), 32) & M64
    if k == 5:
        return rnd.getrandbits(32)
    if k == 6:
        return rnd.getrandbits(64) & rnd.getrandbits(64) & rnd.getrandbits(64)
    return rnd.getrandbits(64)


def dbl(x):
    return struct.unpack('>Q', struct.pack('>d', x))[0]


SEDGE = [0, 1, 2, 0x7FFFFF, 0x400000, 0x800000, 0x800001, 0x7F7FFFFF, 0x7F7FFFFE, SP.inf, 0x7FC00000, 0x7F800001, 0x7FBFFFFF, 0x7FFFFFFF, 0x3F800000,
         0x3F7FFFFF, 0x3F800001, 0x3F000000, 0x3EFFFFFF, 0x40000000, 0x3FC00000, 0x40200000, 0x4B000000, 0x4B000001, 0x4AFFFFFF, 0x4EFFFFFF, 0x4F000000,
         0x4F000001, 0x4F7FFFFF, 0x4F800000, 0x5F000000, 0x5EFFFFFF, 0x34000000, 0x33800000]
DEDGE = [single_to_double(x) for x in SEDGE] + [dbl(x) for x in (
    2147483647.0, 2147483647.5, 2147483646.5, 2147483648.0, 2147483648.5, 2147483649.0, 4294967296.0, 9223372036854774784.0, 9223372036854775808.0,
    0.1, 4503599627370496.5, 4503599627370495.5, 9007199254740993.0, 3.4028235677973366e38, 3.4028235677973362e38, 1.401298464324817e-45,
    7.006492321624085e-46, 1.1754943508222874e-38, 1e-300, 1e300, 5e-324, 2.2250738585072014e-308, 1.7976931348623157e308)] + [
    0x7FF0000000000001, 0x7FF8000000000001, 0x7FF7FFFFFFFFFFFF, 0x3FF0000010000000, 0x3FF0000030000000, 0x3FF000000FFFFFFF, 0x3FF0000010000001]


def sp():
    """a single precision encoding"""
    k = rnd.randrange(10)
    if k < 4:
        b = rnd.choice(SEDGE)
    elif k < 7:
        b = (rnd.randrange(100, 160) << 23) | rnd.getrandbits(23)
    elif k == 7:
        b = (rnd.randrange(110, 145) << 23) | rnd.getrandbits(8) << 15
    elif k == 8:
        b = rnd.getrandbits(23)
    else:
        b = rnd.getrandbits(31)
    return b | rnd.getrandbits(1) << 31


def dp():
    k = rnd.randrange(8)
    if k < 3:
        b = rnd.choice(DEDGE)
    elif k < 5:
        b = rnd.randrange(960, 1100) << 52 | rnd.getrandbits(52)
    elif k == 5:
        b = single_to_double(sp()) & (1 << 63) - 1
    elif k == 6:
        b = rnd.randrange(1015, 1090) << 52 | rnd.getrandbits(12) << 40
    else:
        b = rnd.getrandbits(63)
    return b | rnd.getrandbits(1) << 63


def fp_triples(single):
    """(a, b, c) with the correlations that break sloppy multiply-add code"""
    one = sp if single else dp
    F = SP if single else DP
    k = rnd.randrange(6)
    a, b, c = one(), one(), one()
    if k == 0 or k == 1:      # near or exact cancellation against the product
        a = rnd.randrange(F.bias - 10, F.bias + 10) << F.mb | rnd.getrandbits(F.mb)
        c = rnd.randrange(F.bias - 10, F.bias + 10) << F.mb | rnd.getrandbits(F.mb // 2 if k else F.mb) << (F.mb - F.mb // 2 if k else 0)
        if k:
            a &= ~((1 << F.mb - F.mb // 2) - 1)
        b = f_mul(a, c, F) ^ (F.sign if rnd.getrandbits(1) else 0)
    elif k == 2:              # the product is a rounding tie and b decides the direction from far below
        h = (F.mb + 3) // 2
        while True:
            x, y = (rnd.getrandbits(n) | 1 << n - 1 | 1 for n in (h, F.mb + 3 - h))
            if (x * y).bit_length() == F.mb + 2:
                break
        a, c = m.pack(0, x, 0, F), m.pack(rnd.getrandbits(1), y, 0, F)
        b = m.pack(rnd.getrandbits(1), 1, rnd.choice([-20, -30, -40, -60, -90, -120]), F)
    elif k == 3:
        b = rnd.choice([0, F.sign])
    return a, b, c


def elems(n):
    w = 8 * n
    e = [0, 1, (1 << w) - 1, 1 << w - 1, (1 << w - 1) - 1, (1 << w - 1) + 1, (1 << w) - 2]
    return m.un([rnd.choice(e) if rnd.random() < .6 else rnd.getrandbits(w) for _ in range(16 // n)], n)


def vint():
    k = rnd.randrange(6)
    if k < 3:
        return elems((1, 2, 4)[k])
    if k == 3:
        return bytes([rnd.getrandbits(8)] * 16)
    return rnd.randbytes(16)


# ------------------------------------------------------------------ words to test
def load_words(path):
    forms = collections.defaultdict(list)
    for line in open(path):
        w, n, a = line.split()
        f = m.form(int(w, 16))
        if f is None:
            if int(w, 16) == 0:
                continue            # an illegal instruction: the translator traps there
            sys.exit(f'the model does not know {w} at {a}')
        forms[f].append(int(w, 16))
    return forms


def valid(w):
    """rejects encodings the ISA calls invalid"""
    k, i = m.key(w), m.I(w, 0)
    kind = m.OPS[k][1]
    if isinstance(kind, tuple):
        if kind[4] and (i.A == 0 or (i.A == i.D and kind[0] == 'mem')):
            return False
        n = (i.B or 32) + 3 >> 2
        if k == (31, 597) and any((i.D + j) % 32 == i.A for j in range(n)):
            return False
        if k == (46,) and i.A >= i.D:
            return False
        if kind[1] == 'D' and i.A == 0 and kind[2] == 128:
            return False
    if kind == 'br' and w >> 26 in (16, 18) and w & 2:
        return False                # absolute targets lie outside the test's text range
    if kind == 'br' and (w >> 26 == 18 and not w & 0x3FFFFFC or w >> 26 == 16 and not w & 0xFFFC):
        return False                # branch to itself
    if kind == 'br' and k == (19, 528) and not i.BO & 4:
        return False
    if k == (31, 19) and w >> 20 & 1 or k == (31, 144) and w >> 20 & 1:
        return bin(w >> 12 & 255).count('1') == 1
    if k == (63, 711) and w >> 25 & 1:
        return False
    return True


def mix(f, pool):
    """a word of form f with fields taken from several words of that form"""
    for _ in range(50):
        a, b, c, d = (rnd.choice(pool) for _ in range(4))
        w = a & 0xFC000000 | b & 0x3E00000 | c & 0x1F0000 | d & 0xFFFF
        if m.form(w) == f and valid(w):
            return w


def synth(k):
    """a word for decode key k with random fields"""
    for _ in range(2000):
        r = rnd.getrandbits(26)
        if k[0] == 'va':
            w = 4 << 26 | r & ~63 | k[1]
        elif k[0] == 'vc':
            w = 4 << 26 | r & ~1023 | k[1]
        elif k[0] == 'vx':
            w = 4 << 26 | r & ~2047 | k[1]
        elif k[0] in (58, 62):
            w = k[0] << 26 | r & ~3 | k[1]
        elif len(k) == 1:
            w = k[0] << 26 | r
        else:
            w = k[0] << 26 | r & ~2047 | k[1] << 1 | (r & 1 if k[0] == 31 and k[1] in m.RECORD or k[0] == 19 and k[1] in (16, 528) else 0)
            if k[0] == 30:
                w = k[0] << 26 | r & ~30 | (k[1] << 2 | r & 2 if k[1] < 8 else k[1] << 1)
            elif k[0] in (59, 63) and k[1] in m.A_FORM:
                w = k[0] << 26 | r & ~63 | k[1] << 1
        if k == (31, 339) or k == (31, 467):
            w = w & ~0x1FF800 | rnd.choice([1, 8, 9]) << 16
        if k == (31, 371):
            w = w & ~0x1FF800 | (rnd.choice([268, 269]) & 31) << 16 | 8 << 11
        if m.key(w) == k and m.form(w) and valid(w):
            return w
    return None


# ------------------------------------------------------------------ input states
BASES = []


def make_bases(n):
    for _ in range(n):
        s = m.St()
        s.r = [rnd.getrandbits(64) for _ in range(32)]
        s.f = [rnd.randrange(900, 1150) << 52 | rnd.getrandbits(1) << 63 | rnd.getrandbits(52) for _ in range(32)]
        s.v = [rnd.randbytes(16) for _ in range(32)]
        s.cr, s.lr, s.ctr, s.vrsave = rnd.getrandbits(32), rnd.getrandbits(64), rnd.getrandbits(64), rnd.getrandbits(32)
        s.ca, s.ov, s.so = (rnd.getrandbits(1) for _ in range(3))
        BASES.append(s)


def clone(b):
    s = m.St()
    s.r, s.f, s.v = list(b.r), list(b.f), list(b.v)
    s.cr, s.lr, s.ctr, s.vrsave, s.ca, s.ov, s.so = b.cr, b.lr, b.ctr, b.vrsave, b.ca, b.ov, b.so
    return s


def prepare(s, w, n):
    """operands for case number n of the instruction w"""
    k, i = m.key(w), m.I(w, 0)
    name, kind, _ = m.OPS[k]
    if isinstance(kind, tuple):
        return prepare_mem(s, i, name, kind, n)
    if kind == 'int':
        s.ca, s.so, s.ov = (rnd.getrandbits(1) for _ in range(3))
        if k[0] == 19 or k == (31, 19):
            s.cr = rnd.getrandbits(32)
        for r in {i.D, i.A, i.B}:
            s.r[r] = g64()
        t = rnd.randrange(6)
        if t == 0:
            s.r[i.A] = s.r[i.B]
        elif t == 1:
            s.r[i.B] = ~s.r[i.A] & M64 if k[0] == 31 else s.r[i.B]
        if k in ((2,), (3,), (10,), (11,)) and t < 3:       # immediates: equal or next to the operand
            v = i.UI if k == (10,) else i.SI
            s.r[i.A] = (v + rnd.choice([0, 0, 1, -1]) & (M64 if rnd.getrandbits(1) else M32)) | (rnd.getrandbits(32) << 32 if rnd.getrandbits(1) else 0)
        if k[0] == 31 and k[1] in (24, 536, 27, 539, 792, 794) and t < 4:
            s.r[i.B] = rnd.choice([0, 1, 30, 31, 32, 33, 62, 63, 64, 65, 126, 127, 128, 160]) | (rnd.getrandbits(32) << 32 if t == 0 else 0)
        if k in ((31, 467), (31, 339)):
            s.lr, s.ctr, s.vrsave = g64(), g64(), rnd.getrandbits(32)
    elif kind == 'br':
        s.ctr = rnd.choice([0, 1, 2, M32 + 1, M32 + 2, M64, 1 << 63, g64()])
        s.cr = rnd.choice([0, M32, rnd.getrandbits(32)])
        if k == (19, 528):
            s.ctr = rnd.choice(RECORDERS) | rnd.randrange(4)
        if k == (19, 16) and i.Rc:
            s.lr = rnd.choice(RECORDERS) | rnd.randrange(4)
    elif kind in ('fp64', 'fp32'):
        s.fpscr = rnd.choice([0] * 12 + [1, 2, 3]) if name not in ('fres', 'frsqrte', 'frsqrtes') else 0
        t = fp_triples(kind == 'fp32')
        if kind == 'fp32':                                   # the ISA requires single precision operands here
            t = [single_to_double(x) for x in t]
        for r, v in zip((i.A, i.B, i.C), t):
            s.f[r] = v
        if rnd.randrange(8) == 0:
            s.f[i.A] = s.f[i.B]
        if name == 'frsp' and rnd.getrandbits(1):             # at and around single precision ties
            s.f[i.B] = single_to_double(sp()) & ~0x1FFFFFFF | rnd.choice([0x10000000, 0x10000001, 0x0FFFFFFF, 0x1FFFFFFF])
    elif kind == 'cvt':
        s.fpscr = rnd.choice([0, 0, 0, 1, 2, 3])
        s.f[i.B] = dp()
        t = rnd.randrange(5)
        if t == 0:
            s.f[i.B] = dbl(rnd.randrange(-9, 10) + .5)
        elif t == 1:
            s.f[i.B] = dbl(sx(g64(), 32) + rnd.choice([0, .5, .25, .75]))
        elif t == 2 or name == 'fcfid':
            s.f[i.B] = g64()
    elif kind == 'fps':
        s.fpscr = rnd.getrandbits(32) & m.FPS
        s.f[i.B] = rnd.getrandbits(64)
    elif kind in ('vi', 'vbits', 'vf', 'vexp', 'vcvt'):
        prepare_vec(s, i, name, kind)
    else:
        assert kind == 'nop', kind


def prepare_vec(s, i, name, kind):
    if kind in ('vi', 'vbits'):
        for r in (i.A, i.B, i.C):
            s.v[r] = vint()
        if rnd.randrange(3) == 0:                             # some or all elements equal
            s.v[i.B] = s.v[i.A] if rnd.getrandbits(1) else s.v[i.A][:8] + s.v[i.B][8:]
        if kind == 'vbits':
            n = rnd.randrange(8)
            s.v[i.B] = bytes(rnd.getrandbits(8) & 0xF8 | n for _ in range(16))
        return
    tr = [fp_triples(True) for _ in range(4)]
    if kind == 'vexp':
        tr = [(a, rnd.choice([b, f_round(dbl(rnd.uniform(-155, 130)), DP, SP)]), c) for a, b, c in tr]
    if kind == 'vcvt':                                        # spread over the range the scale makes interesting
        tr = [(a, rnd.choice([b, (rnd.randrange(125, 161) - i.A) % 255 << 23 | rnd.getrandbits(23) | rnd.getrandbits(1) << 31]), c) for a, b, c in tr]
    if name.startswith('vcmp') and rnd.randrange(3):          # ordered pairs are what the all/none bits need
        op = rnd.randrange(4)
        tr = [(a, a if op == 0 else a ^ SP.sign if op == 1 else (a & ~SP.sign) + (op == 2) & M32, c) for a, b, c in tr]
    for r, n in ((i.A, 0), (i.B, 1), (i.C, 2)):
        s.v[r] = m.un([t[n] for t in tr], 4)


def prepare_mem(s, i, name, kind, n):
    cls, f, size, align, upd = kind
    t = WIN + 0x200 + rnd.randrange(0, 0x900) // align * align
    if cls == 'vmem':
        t = t & ~15 | n % 16
    if cls != 'res':
        for r in (i.D,):
            s.r[r], s.v[r] = g64(), rnd.randbytes(16)
            s.f[r] = dp()
            while cls == 'fmem4' and double_to_single(s.f[r]) is None:
                s.f[r] = rnd.choice([dp(), single_to_double(sp()), rnd.randrange(874, 900) << 52 | rnd.getrandbits(52)])
    else:
        s.r[i.D] = g64()
    if f in ('D', 'DS'):
        d = i.SI & ~3 if f == 'DS' else i.SI
        if i.A:
            if align > 1:
                t = (t & ~3)
            s.r[i.A] = t - d
        else:
            t = d & M32
    elif f == 'S':
        if i.A:
            s.r[i.A] = t
    elif not i.A:
        s.r[i.B] = t
    elif i.A == i.B:
        t &= ~1
        s.r[i.A] = t >> 1
    else:
        x = rnd.choice([0, 4, 16, -16, 0x700, -0x700, rnd.randrange(-0x800, 0x800)])
        p, q = (i.A, i.B) if rnd.getrandbits(1) else (i.B, i.A)
        s.r[p], s.r[q] = t - x, x & M64
    ea = m.eff(s, i, f)
    if f == 'S' and not i.A or ea > M32:
        return False
    if WIN <= ea < WIN + 0x1000:
        if name.startswith('lfs'):
            s.store(ea, 4, sp())
        elif name.startswith('lfd'):
            s.store(ea, 8, dp())
        elif name[0] == 'l':
            s.store(ea, min(size, 8), g64() if rnd.getrandbits(1) else rnd.getrandbits(64))
    if name in ('stwcx.', 'stdcx.'):
        cur = s.load(ea, size)
        s.so = rnd.getrandbits(1)
        s.res = [(ea, size, cur), (ea, size, cur), (ea, size, cur ^ 1 << rnd.randrange(8 * size)), (ea ^ 2 * size, size, cur), None][n % 5]
    return True


# ------------------------------------------------------------------ snippets and cases
class Out:
    def __init__(o):
        o.snips, o.cases, o.starts, o.exits = [], [], set(), set()
        o.at = {'seq': 0x100000, 'br': 0x4000000}

    def place(o, words):
        """an address where neither the snippet nor a place it jumps to collides with another snippet's start"""
        kind = 'br' if any(m.OPS[m.key(w)][1] == 'br' for w in words) else 'seq'
        a = o.at[kind]
        while True:
            exits = {a + 4 * len(words)}
            for n, w in enumerate(words):
                if w >> 26 == 18:
                    exits.add(a + 4 * n + sx(w & 0x3FFFFFC, 26))
                elif w >> 26 == 16:
                    exits.add(a + 4 * n + sx(w & 0xFFFC, 16))
            if a not in o.exits and not exits & (o.starts | {a}):
                break
            a += 4
        o.starts.add(a)
        o.exits |= exits
        o.at[kind] = a + 4 * len(words) + 4
        o.snips.append((a, words))
        return a


def encode(kind, idx, val, tol=None):
    c, arg = tol or (None, 0)
    if kind == 'v':
        hi, lo = struct.unpack('>QQ', val)
    else:
        hi, lo = val if isinstance(val, tuple) else (val, 0)
    if c == 'mask':
        lo, arg = arg, 0
    return struct.pack('<BBHIQQ', KINDS.index(kind), idx, CMP[c], arg, hi & M64, lo & M64)


def diff(a, b, tol, outp):
    """records that turn state a into state b"""
    out = []
    for k in 'rfv':
        x, y = getattr(a, k), getattr(b, k)
        for n in range(32):
            t = tol.get((k, n))
            if x[n] != y[n] or t:
                out.append(encode(k, n, y[n], t))
    for k in ('cr', 'lr', 'ctr', 'fpscr', 'vrsave'):
        t = tol.get((k, 0))
        if getattr(a, k) != getattr(b, k) or t:
            out.append(encode(k, 0, getattr(b, k), t))
    if (a.ca, a.ov, a.so) != (b.ca, b.ov, b.so):
        out.append(encode('xer', 0, m.xer(b)))
    touched = {x & ~7 for x in b.mem if b.mem[x] != (a.mem[x] if x in a.mem else m.mem_init(x))} | ({x & ~7 for x in b.mem} if not outp else set())
    for x in sorted(touched):
        out.append(encode('mem', 0, (x, b.load(x, 8))))
    if outp:
        for p in b.log:
            out.append(encode('log', 0, -p if p < 0 else p, ('mask', 1) if p < 0 else None))
    elif b.res:
        out.append(encode('res', b.res[1], (b.res[0], b.res[2])))
    return out


def add_case(o, addr, words, s, base):
    inp = diff(BASES[base], s, {}, False)
    e = clone(s)
    e.mem, e.fpscr, e.res = dict(s.mem), s.fpscr, s.res
    m.run(e, words, addr)
    exp = diff(s, e, e.tol, True)
    o.cases.append((addr, base, inp, exp))
    return e


def add_word(o, w, ncase):
    addr = o.place([w])
    done = 0
    for n in range(ncase):
        base = rnd.randrange(len(BASES))
        s = clone(BASES[base])
        if prepare(s, w, n) is False:
            continue
        add_case(o, addr, [w], s, base)
        done += 1
    return done > 0


def add_sequences(o, forms, count):
    """straight runs of game instructions: register interplay, CA and CR chains, fused multi-instruction idioms"""
    pool = [w for f, ws in forms.items() for w in ws[:400] if m.OPS[m.key(w)][1] in ('int', 'vi') and not f.startswith(
        ('mulhw', 'div', 'mfocrf', 'tw', 'mftb', 'mfspr 268'))]
    by = collections.defaultdict(list)
    for w in pool:
        by[m.form(w)].append(w)
    names = sorted(by)
    for _ in range(count):
        ws = [rnd.choice(by[rnd.choice(names)]) for _ in range(rnd.randrange(3, 16))]
        a = o.place(ws)
        for _ in range(6):
            b = rnd.randrange(len(BASES))
            s = clone(BASES[b])
            for r in range(32):
                if rnd.getrandbits(1):
                    s.r[r] = g64()
                if rnd.getrandbits(1):
                    s.v[r] = vint()
            add_case(o, a, ws, s, b)

    def x31(x, d, a, b, r=0):
        return 31 << 26 | d << 21 | a << 16 | b << 11 | x << 1 | r
    lw, sw, ld, sd = 20, 150, 84, 214
    res = [[x31(l, 5, 0, 3), x31(st, 6, 0, 3, 1)] for l, st in ((lw, sw), (ld, sd))]                       # succeeds
    res += [[x31(l, 5, 0, 3), x31(st, 6, 0, 3, 1), x31(st, 7, 0, 3, 1)] for l, st in ((lw, sw), (ld, sd))]  # the second one fails
    res += [[x31(l, 5, 0, 3), x31(st, 6, 0, 4, 1)] for l, st in ((lw, sw), (ld, sd))]                       # other address
    res += [[x31(l, 5, 0, 3), x31(l, 6, 0, 4), x31(st, 7, 0, 3, 1)] for l, st in ((lw, sw), (ld, sd))]      # reservation moved
    for ws in res:
        a = o.place(ws)
        for _ in range(12):
            b = rnd.randrange(len(BASES))
            s = clone(BASES[b])
            s.r[3] = WIN + 0x400 + 16 * rnd.randrange(16)
            s.r[4] = s.r[3] + rnd.choice([8, -8, 16])
            s.r[6], s.r[7], s.so = g64(), g64(), rnd.getrandbits(1)
            add_case(o, a, ws, s, b)


ROTATE = ('rlw', 'rld')


def build(words, seed=1):
    rnd.seed(seed)
    BASES.clear()
    make_bases(6)
    forms = load_words(words)
    o, cover = Out(), {}
    for f in sorted(forms):
        ws = sorted(forms[f])
        rnd.shuffle(ws)
        sig = {}
        for w in ws:                       # one word per distinct immediate field, all of them for the rotates
            i = m.I(w, 0)
            x31 = w >> 26 in (4, 19, 31, 59, 63)
            sig.setdefault(w & (0x7FF if x31 else 0xFC00FFFF), w)
        rot = f.startswith(ROTATE)
        pick = [w for w in sig.values() if valid(w)][:None if rot else 20]
        pick += [w for w in ws if valid(w) and w not in pick][:max(0, 20 - len(pick))]
        pick += [w for w in (mix(f, ws) for _ in range(12)) if w]
        vm = f.startswith(('lv', 'stv'))
        nc = 48 if vm else 8 if rot and len(pick) > 100 else 30
        n = 0
        for w in dict.fromkeys(pick):
            n += bool(add_word(o, w, nc))
        cover[f] = n
    extra = {}
    for k in m.OPS:                        # instructions the model knows and the game may not use
        n = 0
        for _ in range(10):
            w = synth(k)
            if w:
                n += bool(add_word(o, w, 24 if m.OPS[k][1] != 'br' else 30))
        extra[m.OPS[k][0]] = extra.get(m.OPS[k][0], 0) + n
    add_sequences(o, forms, 1500)
    return o, cover, extra


def pack_state(s):
    return struct.pack('<32Q32Q', *s.r, *s.f) + b''.join(s.v) + struct.pack('<QQIIII', s.lr, s.ctr, s.cr, m.xer(s), s.fpscr, s.vrsave)


def main():
    words, out = sys.argv[1:3]
    o, cover, extra = build(words, int(sys.argv[3]) if len(sys.argv) > 3 else 1)
    with open(os.path.join(out, 'snippets.txt'), 'w') as fh:
        for a, ws in o.snips:
            fh.write('%X %s\n' % (a, ' '.join('%08X' % w for w in ws)))
    with open(os.path.join(out, 'cases.bin'), 'wb') as fh:
        fh.write(struct.pack('<II', len(BASES), len(o.cases)) + b''.join(pack_state(b) for b in BASES))
        for a, b, inp, exp in o.cases:
            fh.write(struct.pack('<IHHHH', a, b, len(inp), len(exp), 0) + b''.join(inp) + b''.join(exp))
    none = [f for f, n in cover.items() if not n]
    print(f'game forms {len(cover)}, without a test: {none or "none"}')
    print(f'extra instructions without a test: {[f for f, n in extra.items() if not n] or "none"}')
    print(f'snippets {len(o.snips)}, cases {len(o.cases)}')
    return 1 if none else 0


if __name__ == '__main__':
    sys.exit(main())
