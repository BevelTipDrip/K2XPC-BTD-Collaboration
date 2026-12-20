"""Slow reference model of the SPU, used only by the tests. Registers are 128-bit Python integers in the
SPU's own big-endian numbering and arithmetic is exact, so it shares no tricks with spu_ops.h."""
import os, struct, sys
from fractions import Fraction
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
from spu_isa import *
import gen_tables

M32, M128 = 0xffffffff, (1 << 128) - 1
def W(v): return [v >> 96 & M32, v >> 64 & M32, v >> 32 & M32, v & M32]
def H(v): return [v >> (112 - 16 * k) & 0xffff for k in range(8)]
def Y(v): return [v >> (120 - 8 * k) & 0xff for k in range(16)]
def D(v): return [v >> 64, v & (1 << 64) - 1]
def jw(l): return (l[0] & M32) << 96 | (l[1] & M32) << 64 | (l[2] & M32) << 32 | l[3] & M32
def jh(l): return sum((x & 0xffff) << (112 - 16 * k) for k, x in enumerate(l))
def jy(l): return sum((x & 0xff) << (120 - 8 * k) for k, x in enumerate(l))
def jd(l): return l[0] << 64 | l[1]
def sx(v, b): return (v & (1 << b) - 1) - ((v >> b - 1 & 1) << b)

# ---- extended-range single precision
def val(x):
    e = x >> 23 & 255
    if not e: return Fraction(0)
    v = Fraction((1 << 23) + (x & 0x7fffff)) * Fraction(2) ** (e - 150)
    return -v if x >> 31 else v
def sgl(v):
    """Truncate to extended single; overflow saturates, underflow and zero are +0."""
    if v == 0: return 0
    s = 0x80000000 if v < 0 else 0
    v = abs(v)
    e = v.numerator.bit_length() - v.denominator.bit_length()
    while Fraction(2) ** e > v: e -= 1
    while Fraction(2) ** (e + 1) <= v: e += 1
    if e > 128: return s | 0x7fffffff
    if e < -126: return 0
    return s | (e + 127) << 23 | int(v / Fraction(2) ** e * (1 << 23)) & 0x7fffff

# ---- IEEE double, default rounding, denormal inputs zero
INF, NAN = 'inf', 'nan'
def dval(x, eb=11, fb=52):
    """(sign, kind or Fraction)"""
    s, e, f = x >> (eb + fb), x >> fb & (1 << eb) - 1, x & (1 << fb) - 1
    if e == (1 << eb) - 1: return s, NAN if f else INF
    if e == 0: return s, Fraction(0)
    return s, Fraction((1 << fb) + f) * Fraction(2) ** (e - (1 << eb - 1) + 1 - fb)
def rnd(s, v, eb=11, fb=52):
    bias = (1 << eb - 1) - 1
    if v == INF: return s << (eb + fb) | ((1 << eb) - 1) << fb
    if v == NAN: return ((1 << eb) - 1) << fb | 1 << fb - 1
    if v == 0: return s << (eb + fb)
    e = v.numerator.bit_length() - v.denominator.bit_length()
    while Fraction(2) ** e > v: e -= 1
    while Fraction(2) ** (e + 1) <= v: e += 1
    e = max(e, 1 - bias)
    q = v / Fraction(2) ** (e - fb)
    n = q.numerator // q.denominator
    r = q - n
    if r > Fraction(1, 2) or r == Fraction(1, 2) and n & 1: n += 1
    if n >> fb + 1: n >>= 1; e += 1
    if e > bias: return rnd(s, INF, eb, fb)
    b = (e + bias << fb) + n - (1 << fb) if n >> fb else n
    return s << (eb + fb) | b
def dfma(a, b, c, negc=False, negr=False):
    (sa, va), (sb, vb), (sc, vc) = dval(a), dval(b), dval(c)
    sc ^= negc
    sp = sa ^ sb
    if NAN in (va, vb, vc): return rnd(0, NAN)
    if INF in (va, vb):
        if va == 0 or vb == 0 or (vc == INF and sc != sp): return rnd(0, NAN)
        s, v = sp, INF
    elif vc == INF: s, v = sc, INF
    else:
        p = va * vb
        t = (-p if sp else p) + (-vc if sc else vc)
        s = int(t < 0) if t else sp & sc
        v = abs(t)
    return rnd(s ^ negr, v)
ONE = 0x3ff0000000000000
def dcmp(a, b, mag):
    """-1, 0, 1 or None (unordered); denormals compare as zero"""
    (sa, va), (sb, vb) = dval(a), dval(b)
    if NAN in (va, vb): return None
    big = Fraction(2) ** 2000
    f = lambda s, v: (big if v == INF else v) * (-1 if s and not mag else 1)
    x, y = f(sa, va), f(sb, vb)
    return (x > y) - (x < y)

def estimate(x, sqrt):
    e, f, s = x >> 23 & 255, x & 0x7fffff, x >> 31
    if sqrt: s = 0
    if e == 0: return s << 31 | 0x7fffffff
    if sqrt:
        u = e - 127
        oe, t = 127 - 1 - u // 2, gen_tables.rsqrt[(e & 1) << 5 | f >> 18]
    else: oe, t = 253 - e, gen_tables.recip[f >> 18]
    return s << 31 | (oe << 23 | t if oe > 0 else 0)
def interpolate(a, b):
    e = b >> 23 & 255
    if e == 0: return 0
    v = (1 + Fraction(b >> 10 & 0x1fff, 8192)) - Fraction(b & 0x3ff, 8192) * Fraction(a & 0x7ffff, 1 << 19)
    return sgl((-v if b >> 31 else v) * Fraction(2) ** (e - 127))

def alu(i, a, b, c, t):
    """Result of a register instruction. a, b, c, t are RA, RB, RC and the old RT."""
    n, im = i.name, i.imm
    A, B, T = W(a), W(b), W(t)
    ww = lambda f: jw([f(x, y) for x, y in zip(A, B)])
    hh = lambda f: jh([f(x, y) for x, y in zip(H(a), H(b))])
    bb = lambda f: jy([f(x, y) for x, y in zip(Y(a), Y(b))])
    wt = lambda f: jw([f(x, y, z & 1) for x, y, z in zip(A, B, T)])
    m = lambda f, ones: (lambda x, y: ones if f(x, y) else 0)
    s32, s16, s8 = (lambda x: sx(x, 32)), (lambda x: sx(x, 16)), (lambda x: sx(x, 8))
    lo, hi = (lambda x: x & 0xffff), (lambda x: x >> 16)
    sh = lambda x, k, bits: x << k & (1 << bits) - 1 if k < bits else 0
    sr = lambda x, k: x >> k
    rl = lambda x, k, bits: (x << k | x >> bits - k) & (1 << bits) - 1
    P = B[0]
    # immediate forms become register forms with the immediate replicated
    if n in ('ai', 'sfi', 'andi', 'ori', 'xori', 'ceqi', 'cgti', 'clgti', 'mpyi', 'mpyui', 'ahi', 'sfhi', 'andhi', 'orhi',
             'xorhi', 'ceqhi', 'cgthi', 'clgthi', 'andbi', 'orbi', 'xorbi', 'ceqbi', 'cgtbi', 'clgtbi'):
        base = {'andbi': 'and', 'orbi': 'or', 'xorbi': 'xor', 'andhi': 'and', 'orhi': 'or', 'xorhi': 'xor'}.get(n, n[:-1])
        size = 1 if n.endswith('bi') else 2 if n.endswith('hi') or n in ('mpyi', 'mpyui') else 4
        if n == 'ahi': base = 'ah'
        if n == 'sfhi': base = 'sfh'
        if n == 'ori': size, base = 4, 'or'
        v = {1: lambda: jy([im] * 16), 2: lambda: jh([im] * 8), 4: lambda: jw([im] * 4)}[size]()
        return alu(i._replace(name=base, imm=0), a, v, c, t)
    if n == 'il': return jw([sx(im, 16)] * 4)
    if n == 'ilh': return jh([im] * 8)
    if n == 'ilhu': return jw([im << 16] * 4)
    if n == 'iohl': return t | jw([im] * 4)
    if n == 'ila': return jw([im] * 4)
    if n == 'fsmbi': return jy([255 * (im >> 15 - k & 1) for k in range(16)])
    if n == 'a': return ww(lambda x, y: x + y)
    if n == 'sf': return ww(lambda x, y: y - x)
    if n == 'ah': return hh(lambda x, y: x + y)
    if n == 'sfh': return hh(lambda x, y: y - x)
    if n == 'cg': return ww(lambda x, y: x + y >> 32)
    if n == 'bg': return ww(lambda x, y: int(y >= x))
    if n == 'addx': return wt(lambda x, y, z: x + y + z)
    if n == 'sfx': return wt(lambda x, y, z: y - x - (1 - z))
    if n == 'cgx': return wt(lambda x, y, z: x + y + z >> 32)
    if n == 'bgx': return wt(lambda x, y, z: int(y - x - (1 - z) >= 0))
    if n == 'mpy': return ww(lambda x, y: s16(lo(x)) * s16(lo(y)))
    if n == 'mpyu': return ww(lambda x, y: lo(x) * lo(y))
    if n == 'mpya': return jw([s16(lo(x)) * s16(lo(y)) + z for x, y, z in zip(A, B, W(c))])
    if n == 'mpyh': return ww(lambda x, y: hi(x) * lo(y) << 16)
    if n == 'mpys': return ww(lambda x, y: s16(lo(x)) * s16(lo(y)) >> 16)
    if n == 'mpyhh': return ww(lambda x, y: s16(hi(x)) * s16(hi(y)))
    if n == 'mpyhhu': return ww(lambda x, y: hi(x) * hi(y))
    if n == 'mpyhha': return jw([s16(hi(x)) * s16(hi(y)) + z for x, y, z in zip(A, B, T)])
    if n == 'mpyhhau': return jw([hi(x) * hi(y) + z for x, y, z in zip(A, B, T)])
    if n == 'clz': return jw([32 - x.bit_length() for x in A])
    if n == 'cntb': return jy([bin(x).count('1') for x in Y(a)])
    if n == 'avgb': return bb(lambda x, y: x + y + 1 >> 1)
    if n == 'absdb': return bb(lambda x, y: abs(x - y))
    if n == 'sumb': return jw([sum(y.to_bytes(4, 'big')) << 16 | sum(x.to_bytes(4, 'big')) for x, y in zip(A, B)])
    if n == 'xsbh': return jh([s8(x) for x in H(a)])
    if n == 'xshw': return jw([s16(x) for x in A])
    if n == 'xswd': return jw([-(A[1] >> 31), A[1], -(A[3] >> 31), A[3]])
    if n == 'and': return a & b
    if n == 'andc': return a & ~b & M128
    if n == 'or': return a | b
    if n == 'orc': return a | ~b & M128
    if n == 'xor': return a ^ b
    if n == 'nand': return ~(a & b) & M128
    if n == 'nor': return ~(a | b) & M128
    if n == 'eqv': return ~(a ^ b) & M128
    if n == 'orx': return (A[0] | A[1] | A[2] | A[3]) << 96
    if n == 'selb': return c & b | ~c & a & M128
    if n == 'shl': return ww(lambda x, y: sh(x, y & 63, 32))
    if n == 'shli': return jw([sh(x, im & 63, 32) for x in A])
    if n == 'shlh': return hh(lambda x, y: sh(x, y & 31, 16))
    if n == 'shlhi': return jh([sh(x, im & 31, 16) for x in H(a)])
    if n == 'rotm': return ww(lambda x, y: sr(x, -y & 63))
    if n == 'rotmi': return jw([sr(x, -im & 63) for x in A])
    if n == 'rotma': return ww(lambda x, y: s32(x) >> (-y & 63))
    if n == 'rotmai': return jw([s32(x) >> (-im & 63) for x in A])
    if n == 'rothm': return hh(lambda x, y: sr(x, -y & 31))
    if n == 'rothmi': return jh([sr(x, -im & 31) for x in H(a)])
    if n == 'rotmah': return hh(lambda x, y: s16(x) >> (-y & 31))
    if n == 'rotmahi': return jh([s16(x) >> (-im & 31) for x in H(a)])
    if n == 'rot': return ww(lambda x, y: rl(x, y & 31, 32))
    if n == 'roti': return jw([rl(x, im & 31, 32) for x in A])
    if n == 'roth': return hh(lambda x, y: rl(x, y & 15, 16))
    if n == 'rothi': return jh([rl(x, im & 15, 16) for x in H(a)])
    k = {'rotqby': P & 15, 'rotqbyi': im & 15, 'rotqbybi': P >> 3 & 15}.get(n)
    if k is not None: return rl(a, 8 * k, 128)
    k = {'shlqby': P & 31, 'shlqbyi': im & 31, 'shlqbybi': P >> 3 & 31}.get(n)
    if k is not None: return sh(a, 8 * k, 128)
    k = {'rotqmby': -P & 31, 'rotqmbyi': -im & 31, 'rotqmbybi': -(P >> 3) & 31}.get(n)
    if k is not None: return sr(a, 8 * k)
    if n in ('rotqbi', 'rotqbii'): return rl(a, (P if n == 'rotqbi' else im) & 7, 128)
    if n in ('shlqbi', 'shlqbii'): return sh(a, (P if n == 'shlqbi' else im) & 7, 128)
    if n in ('rotqmbi', 'rotqmbii'): return sr(a, -(P if n == 'rotqmbi' else im) & 7)
    if n[0] == 'c' and n[2:] in ('d', 'x') and n[1] in 'bhwd' and len(n) == 3:
        size = {'b': 1, 'h': 2, 'w': 4, 'd': 8}[n[1]]
        at = (A[0] + (im if n[2] == 'd' else P) & 15) // size * size
        r = list(range(16, 32))
        r[at:at + size] = {1: [3], 2: [2, 3], 4: [0, 1, 2, 3], 8: list(range(8))}[size]
        return jy(r)
    if n == 'shufb':
        src = Y(a) + Y(b)
        return jy([0 if x >> 6 == 2 else 0xff if x >> 5 == 6 else 0x80 if x >> 5 == 7 else src[x & 31] for x in Y(c)])
    if n == 'gb': return int(''.join(str(x & 1) for x in A), 2) << 96
    if n == 'gbh': return int(''.join(str(x & 1) for x in H(a)), 2) << 96
    if n == 'gbb': return int(''.join(str(x & 1) for x in Y(a)), 2) << 96
    if n == 'fsm': return jw([-(A[0] >> 3 - k & 1) for k in range(4)])
    if n == 'fsmh': return jh([-(A[0] >> 7 - k & 1) for k in range(8)])
    if n == 'fsmb': return jy([-(A[0] >> 15 - k & 1) for k in range(16)])
    cm = {'ceq': lambda x, y: x == y, 'cgt': lambda x, y: x > y, 'clgt': lambda x, y: x > y}
    if n in cm: return ww(m(lambda x, y: cm[n](s32(x), s32(y)) if n != 'clgt' else x > y, M32))
    if n[:-1] in cm and n[-1] == 'h': return hh(m(lambda x, y: cm[n[:-1]](s16(x), s16(y)) if n != 'clgth' else x > y, 0xffff))
    if n[:-1] in cm and n[-1] == 'b': return bb(m(lambda x, y: cm[n[:-1]](s8(x), s8(y)) if n != 'clgtb' else x > y, 0xff))
    if n == 'fa': return ww(lambda x, y: sgl(val(x) + val(y)))
    if n == 'fs': return ww(lambda x, y: sgl(val(x) - val(y)))
    if n == 'fm': return ww(lambda x, y: sgl(val(x) * val(y)))
    if n in ('fma', 'fms', 'fnms'):
        f = {'fma': lambda p, z: p + z, 'fms': lambda p, z: p - z, 'fnms': lambda p, z: z - p}[n]
        return jw([sgl(f(val(x) * val(y), val(z))) for x, y, z in zip(A, B, W(c))])
    if n == 'fceq': return ww(m(lambda x, y: val(x) == val(y), M32))
    if n == 'fcmeq': return ww(m(lambda x, y: abs(val(x)) == abs(val(y)), M32))
    if n == 'fcgt': return ww(m(lambda x, y: val(x) > val(y), M32))
    if n == 'fcmgt': return ww(m(lambda x, y: abs(val(x)) > abs(val(y)), M32))
    tr = lambda v: int(v)  # Fraction -> int truncates toward zero
    if n == 'cflts': return jw([max(-2**31, min(2**31 - 1, tr(val(x) * 2 ** (173 - im)))) for x in A])
    if n == 'cfltu': return jw([max(0, min(2**32 - 1, tr(val(x) * 2 ** (173 - im)))) for x in A])
    if n == 'csflt': return jw([sgl(Fraction(s32(x), 2 ** (155 - im))) for x in A])
    if n == 'cuflt': return jw([sgl(Fraction(x, 2 ** (155 - im))) for x in A])
    if n == 'frest': return jw([estimate(x, False) for x in A])
    if n == 'frsqest': return jw([estimate(x, True) for x in A])
    if n == 'fi': return ww(interpolate)
    dd = lambda f: jd([f(x, y, z) for x, y, z in zip(D(a), D(b), D(t))])
    if n == 'dfa': return dd(lambda x, y, z: dfma(x, ONE, y))
    if n == 'dfs': return dd(lambda x, y, z: dfma(x, ONE, y, negc=True))
    if n == 'dfm':
        def mul(x, y, z):
            s = (x ^ y) >> 63
            return dfma(x, y, s << 63)
        return dd(mul)
    if n == 'dfma': return dd(dfma)
    if n == 'dfms': return dd(lambda x, y, z: dfma(x, y, z, negc=True))
    if n == 'dfnms': return dd(lambda x, y, z: dfma(x, y, z, negc=True, negr=True))
    if n == 'dfnma': return dd(lambda x, y, z: dfma(x, y, z, negr=True))
    if n == 'fesd': return jd([rnd(*dval(x, 8, 23)) for x in (A[0], A[2])])
    if n == 'frds': return jw([rnd(*dval(D(a)[0]), 8, 23), 0, rnd(*dval(D(a)[1]), 8, 23), 0])
    M64 = (1 << 64) - 1
    if n in ('dfcgt', 'dfcmgt'): return dd(lambda x, y, z: M64 if dcmp(x, y, n == 'dfcmgt') == 1 else 0)
    if n in ('dfceq', 'dfcmeq'): return dd(lambda x, y, z: M64 if dcmp(x, y, n == 'dfcmeq') == 0 else 0)
    raise NotImplementedError(n)

class Stop(Exception): pass

class Machine:
    """Interprets code for differential tests. Channels return a fixed sequence; commands do nothing."""
    def __init__(s, ls, regs, pc, stop):
        s.ls, s.r, s.pc, s.stop, s.chan, s.log, s.steps = bytearray(ls), list(regs), pc, stop, 0, [], 0
        s.wild, s.called_stop = [], False  # indirect transfers (source, target)
        s.latch, s.fetch_ok, s.store_ok = [0] * 5, lambda a: True, lambda a: True
    def w0(s, r): return s.r[r] >> 96
    def rd(s, a): a &= 0x3fff0; return int.from_bytes(s.ls[a:a + 16], 'big')
    def run(s, limit):
        r = s.r
        while s.pc != s.stop:
            s.steps += 1
            if s.steps > limit: raise Stop('limit')
            pc = s.pc
            if not s.fetch_ok(pc): raise Stop('extern')
            i = decode(struct.unpack_from('>I', s.ls, pc)[0], pc)
            if not i: raise Stop('undecodable')
            n, nx, link = i.name, pc + 4 & 0x3ffff, (pc + 4 & 0x3ffff) << 96
            if n in NO_EFFECT and n not in ('stop', 'stopd'): pass
            elif n in ('lqd', 'stqd', 'lqx', 'stqx', 'lqa', 'stqa', 'lqr', 'stqr'):
                a = {'d': lambda: s.w0(i.ra) + i.imm * 16, 'x': lambda: s.w0(i.ra) + s.w0(i.rb), 'a': lambda: absaddr(i),
                     'r': lambda: pcrel(i)}[n[-1]]() & 0x3fff0
                if n[0] == 'l': r[i.rt] = s.rd(a)
                elif not s.store_ok(a): raise Stop('store into constant data')
                else: s.ls[a:a + 16] = r[i.rt].to_bytes(16, 'big')
            elif n in ('br', 'bra'): nx = target(i)
            elif n in ('brsl', 'brasl'): nx = target(i); r[i.rt] = link
            elif n in ('brz', 'brnz', 'brhz', 'brhnz'):
                v = s.w0(i.rt) & (0xffff if 'h' in n else M32)
                if (v == 0) == (n in ('brz', 'brhz')): nx = target(i)
            elif n in IND_COND:
                v = s.w0(i.rt) & (0xffff if 'h' in n else M32)
                if (v == 0) == (n in ('biz', 'bihz')): nx = s.w0(i.ra) & 0x3fffc
            elif n == 'bi': nx = s.w0(i.ra) & 0x3fffc
            elif n == 'iret': nx = s.stop          # tests set SRR0 to the stop address
            elif n == 'bisl': nx = s.w0(i.ra) & 0x3fffc; r[i.rt] = link
            elif n in ('rdch', 'rchcnt'): r[i.rt] = s.channel() << 96
            elif n == 'wrch':
                if 16 <= i.ra <= 20: s.latch[i.ra - 16] = s.w0(i.rt)
                else: s.log += [i.ra, s.w0(i.rt)] + (s.latch if i.ra == 21 else [])
            elif n in ('stop', 'stopd', 'bisled', 'heq', 'heqi', 'hgt', 'hgti', 'hlgt', 'hlgti', 'mfspr', 'mtspr',
                       'fscrrd', 'fscrwr'): raise Stop(n)
            else:
                r[i.rt] = alu(i, r[i.ra], r[i.rb], r[i.rc], r[i.rt])
            if n[:2] == 'bi':
                if n == 'bisl' and nx == s.stop: s.called_stop = True
                if nx not in (pc + 4, s.stop): s.wild.append((pc, nx))
            s.pc = nx
    def channel(s):
        s.chan += 1
        return s.chan * 0x9e3779b1 & 0x3f
