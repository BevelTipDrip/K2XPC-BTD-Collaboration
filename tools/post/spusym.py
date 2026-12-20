"""Runs one SPU job from a snapshot of its local store and keeps, beside every value, the formula that made it.
run(path) -> Job with .puts [(ls, ea, size)], .expr(addr, size): the formula of the bytes the program wrote there."""
import sys, os, struct
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'spurecomp'))
from spu_isa import decode, target, pcrel, absaddr
M32 = 0xFFFFFFFF
sx = lambda v, b: v - (1 << b) if v >> (b - 1) & 1 else v
# ---- numbers: SPU single precision: no infinities, no denormals, truncation
def f2d(u):
    e = u >> 23 & 255
    if not e: return 0.0
    v = (1 + (u & 0x7FFFFF) / 8388608.0) * 2.0 ** (e - 127); return -v if u >> 31 else v
def d2f(v):
    if v == 0: return 0
    s = 0x80000000 if v < 0 else 0; v = abs(v)
    import math; m, e = math.frexp(v); e += 126
    if e <= 0: return 0
    if e > 255: return s | 0x7FFFFFFF
    return s | e << 23 | (int(m * 16777216.0) & 0x7FFFFF)
# ---- formulas. A node is (op, args..., ) in a table; a byte's shadow is (node, k): byte k of it, highest first
class Sym:
    def __init__(s): s.n = []; s.ix = {}; s.size = []; s.val = []
    def mk(s, op, size, val, *a):
        k = (op, size) + a; i = s.ix.get(k)
        if i is None: i = len(s.n); s.n.append((op,) + a); s.ix[k] = i; s.size.append(size); s.val.append(val)
        return i
class Reg:
    __slots__ = ('b', 's')
    def __init__(r, b, s=None): r.b = b; r.s = s
class Job:
    def __init__(j, path, regions, stop=3000000, trace=False):
        d = open(path, 'rb').read(); j.ls = bytearray(d[:0x40000]); j.r = [Reg(bytes(d[0x40000 + k * 16:0x40010 + k * 16][::-1])) for k in range(128)]; j.base, j.pc, j.ret, _ = struct.unpack('<4I', d[0x40800:0x40810])
        j.y = Sym(); j.sh = {}; j.regions = regions; j.puts = []; j.gets = []; j.mfc = {}; j.count = 0; j.dec = {}; j.calls = []; j.forks = {}
        j.run(stop, trace)
    def region(j, a):
        for n, lo, hi in j.regions:
            if lo <= a < hi: return (n, a - lo)
    def load(j, a):
        a &= 0x3FFF0; b = bytes(j.ls[a:a + 16]); s = [None] * 16; any_ = False
        for k in range(16):
            if a + k in j.sh: s[k] = j.sh[a + k]
            else:
                q = j.region(a + k)
                if q: s[k] = (j.y.mk('in', 1, b[k], *q), 0)
            any_ |= s[k] is not None
        return Reg(b, s if any_ else None)
    def load_at(j, a, *regs): # a load whose address depends on the picture: each byte remembers the address' formula
        r = j.load(a); q = [j.lane(x, 0, 4) for x in regs]
        if all(x[1] is None for x in q): return r
        x = j.y.mk('add', 4, a & M32, *[j.arg(v, n, 4) for v, n in q]) if len(q) > 1 else q[0][1]; a &= 0x3FFF0; s = []
        for k in range(16): t = r.s[k] if r.s else ('c', r.b[k]); s.append((j.y.mk('at', 1, r.b[k], t, x, ('i', k)), 0))
        return Reg(r.b, s)
    def store(j, a, r):
        a &= 0x3FFF0; j.ls[a:a + 16] = r.b
        for k in range(16): j.sh[a + k] = r.s[k] if r.s else None
    # lanes
    def lane(j, r, o, n):
        v = int.from_bytes(r.b[o:o + n], 'big')
        if r.s is None: return v, None
        t = r.s[o:o + n]
        if all(x is None for x in t): return v, None
        f = t[0]
        if f is not None and f[1] == 0 and j.y.size[f[0]] == n and all(x is not None and x[0] == f[0] and x[1] == k for k, x in enumerate(t)): return v, f[0]
        return v, j.y.mk('pack', n, v, *[x if x is not None else ('c', r.b[o + k]) for k, x in enumerate(t)])
    def out(j, vals, n): # [(value, node)] -> Reg
        b = b''.join((v & (1 << 8 * n) - 1).to_bytes(n, 'big') for v, _ in vals)
        if all(x is None for _, x in vals): return Reg(b)
        s = []
        for _, x in vals: s += [None] * n if x is None else [(x, k) for k in range(n)]
        return Reg(b, s)
    def arg(j, v, x, n): return x if x is not None else ('c', v)
    def map(j, op, n, f, *rs, imm=None):
        o = []
        for k in range(0, 16, n):
            L = [j.lane(r, k, n) for r in rs]; v = f(*[x[0] for x in L]) & (1 << 8 * n) - 1
            o.append((v, None) if all(x[1] is None for x in L) else (v, j.y.mk(op, n, v, *[j.arg(a, b, n) for a, b in L], *(() if imm is None else (('i', imm),)))))
        return j.out(o, n)
    def bitwise(j, op, a, b):
        if a.s is None and b.s is None:
            f = {'and': lambda x, y: x & y, 'or': lambda x, y: x | y, 'xor': lambda x, y: x ^ y, 'nor': lambda x, y: ~(x | y), 'andc': lambda x, y: x & ~y, 'orc': lambda x, y: x | ~y & 255, 'nand': lambda x, y: ~(x & y), 'eqv': lambda x, y: ~(x ^ y)}[op]; return Reg(bytes(f(x, y) & 255 for x, y in zip(a.b, b.b)))
        F = {'and': lambda x, y: x & y, 'or': lambda x, y: x | y, 'xor': lambda x, y: x ^ y, 'nor': lambda x, y: ~(x | y), 'andc': lambda x, y: x & ~y, 'orc': lambda x, y: x | ~y, 'nand': lambda x, y: ~(x & y), 'eqv': lambda x, y: ~(x ^ y)}[op]
        rb = bytearray(16); rs = [None] * 16
        for w in range(0, 16, 4):
            bad = False; t = []
            for k in range(w, w + 4):
                x, y = a.b[k], b.b[k]; sa = a.s[k] if a.s else None; sb = b.s[k] if b.s else None; v = F(x, y) & 255; rb[k] = v
                if sa is None and sb is None: t.append(None); continue
                if op == 'andc' and sb is None: y, opx = ~y & 255, 'and'
                else: opx = op
                if opx == 'and' and sa is None and x in (0, 255): t.append(None if x == 0 else sb); continue
                if opx == 'and' and sb is None and y in (0, 255): t.append(None if y == 0 else sa); continue
                if opx == 'or' and sa is None and x in (0, 255): t.append(None if x == 255 else sb); continue
                if opx == 'or' and sb is None and y in (0, 255): t.append(None if y == 255 else sa); continue
                if opx == 'xor' and sb is None and y == 0: t.append(sa); continue
                if opx == 'xor' and sa is None and x == 0: t.append(sb); continue
                bad = True; t.append(None)
            if bad:
                va, xa = j.lane(a, w, 4); vb, xb = j.lane(b, w, 4); v = F(va, vb) & M32; n = j.y.mk(op, 4, v, j.arg(va, xa, 4), j.arg(vb, xb, 4)); t = [(n, k) for k in range(4)]
            rs[w:w + 4] = t
        return Reg(bytes(rb), rs if any(x is not None for x in rs) else None)
    def selb(j, a, b, m):
        rb = bytes((x & ~z | y & z) & 255 for x, y, z in zip(a.b, b.b, m.b))
        if a.s is None and b.s is None and m.s is None: return Reg(rb)
        rs = [None] * 16
        for w in range(0, 16, 4):
            if (m.s is None or all(x is None for x in m.s[w:w + 4])) and all(z in (0, 255) for z in m.b[w:w + 4]):
                for k in range(w, w + 4): q = b if m.b[k] else a; rs[k] = q.s[k] if q.s else None
            else:
                (va, xa), (vb, xb), (vm, xm) = j.lane(a, w, 4), j.lane(b, w, 4), j.lane(m, w, 4); v = int.from_bytes(rb[w:w + 4], 'big')
                if xa is None and xb is None and xm is None: continue
                n = j.y.mk('sel', 4, v, j.arg(vm, xm, 4), j.arg(vb, xb, 4), j.arg(va, xa, 4)); rs[w:w + 4] = [(n, k) for k in range(4)]
        return Reg(rb, rs if any(x is not None for x in rs) else None)
    def shufb(j, a, b, c):
        rb = bytearray(16); rs = [None] * 16
        for k in range(16):
            z = c.b[k]; zs = c.s[k] if c.s else None
            if z >= 0xC0: rb[k] = 0 if z < 0xE0 and z >= 0xC0 and z < 0xE0 and z >> 5 == 6 and False else (0xFF if z >> 5 == 6 else 0x80)
            elif z >= 0x80: rb[k] = 0
            else: q = b if z & 16 else a; rb[k] = q.b[z & 15]; rs[k] = q.s[z & 15] if q.s else None
            if zs is not None: n = j.y.mk('table', 1, rb[k], zs, ('t', bytes(a.b) + bytes(b.b)), (tuple(a.s) if a.s else None, tuple(b.s) if b.s else None)); rs[k] = (n, 0)
        return Reg(bytes(rb), rs if any(x is not None for x in rs) else None)
    def bytes_rot(j, r, n, mode): # rot left n, shl, shr in bytes
        g = lambda k: (r.b[k], r.s[k] if r.s else None)
        o = [g((k + n) & 15) if mode == 'rot' else (g(k + n) if k + n < 16 else (0, None)) if mode == 'shl' else (g(k - n) if k - n >= 0 else (0, None)) for k in range(16)]
        s = [x[1] for x in o]; return Reg(bytes(x[0] for x in o), s if any(x is not None for x in s) else None)
    def shift(j, name, n, r, amt): # immediate shifts of lanes; whole bytes are moved, so their origin stays visible
        if amt % 8 == 0 and r.s is not None and name in ('shl', 'shr'):
            q = amt // 8; b = bytearray(16); s = [None] * 16
            for w in range(0, 16, n):
                for k in range(n):
                    f = k + q if name == 'shl' else k - q
                    if 0 <= f < n: b[w + k] = r.b[w + f]; s[w + k] = r.s[w + f]
            return Reg(bytes(b), s if any(x is not None for x in s) else None)
        bits = 8 * n; f = {'shl': lambda v: v << amt if amt < bits else 0, 'shr': lambda v: v >> amt if amt < bits else 0, 'sar': lambda v: sx(v, bits) >> min(amt, bits - 1), 'rol': lambda v: v << amt % bits | v >> (bits - amt % bits)}[name]
        return j.map(name, n, f, r, imm=amt)
    def run(j, stop, trace):
        R = j.r; w0 = lambda k: int.from_bytes(R[k].b[:4], 'big'); pref = lambda v: Reg((v & M32).to_bytes(4, 'big') + bytes(12)); spl = lambda v, n: Reg((v & (1 << 8 * n) - 1).to_bytes(n, 'big') * (16 // n))
        s32 = lambda v: sx(v, 32)
        fl = lambda f: lambda *v: d2f(f(*[f2d(x) for x in v]))
        while j.pc != j.ret:
            j.count += 1
            if j.count > stop: raise Exception('too long at %X' % j.pc)
            pc = j.pc & 0x3FFFC; i = j.dec.get(pc)
            if pc in (0x290, 0x1E8, 0x1E0): R[3] = pref(int.from_bytes(j.ls[0x1DC:0x1E0], 'big')); j.pc = w0(0); continue # the kernel: stay with this workload
            if i is None: i = j.dec[pc] = decode(struct.unpack('>I', j.ls[pc:pc + 4])[0], pc)
            if i is None: raise Exception('bad instruction at %X' % pc)
            n = i.name; A, B, C, T, I = i.ra, i.rb, i.rc, i.rt, i.imm; nx = pc + 4; o = None
            if trace: print('%05X %s' % (pc, n))
            if n in ('lnop', 'nop', 'hbr', 'hbra', 'hbrr', 'sync', 'dsync'): pass
            elif n == 'lqd': o = j.load(w0(A) + I * 16) if R[A].s is None else j.load_at(w0(A) + I * 16, R[A])
            elif n == 'lqx': o = j.load(w0(A) + w0(B)) if R[A].s is None and R[B].s is None else j.load_at(w0(A) + w0(B), R[A], R[B])
            elif n == 'lqr': o = j.load(pcrel(i))
            elif n == 'lqa': o = j.load(absaddr(i))
            elif n == 'stqd': j.store(w0(A) + I * 16, R[T])
            elif n == 'stqx': j.store(w0(A) + w0(B), R[T])
            elif n == 'stqr': j.store(pcrel(i), R[T])
            elif n == 'stqa': j.store(absaddr(i), R[T])
            elif n == 'shufb': o = j.shufb(R[A], R[B], R[C])
            elif n == 'selb': o = j.selb(R[A], R[B], R[C])
            elif n == 'a': o = j.map('add', 4, lambda x, y: x + y, R[A], R[B])
            elif n == 'ai': o = j.map('add', 4, lambda x: x + I, R[A], imm=I) if I else R[A]
            elif n == 'ah': o = j.map('addh', 2, lambda x, y: x + y, R[A], R[B])
            elif n == 'ahi': o = j.map('addh', 2, lambda x: x + I, R[A], imm=I)
            elif n == 'sf': o = j.map('sub', 4, lambda x, y: y - x, R[A], R[B])
            elif n == 'sfi': o = j.map('rsubi', 4, lambda x: I - x, R[A], imm=I)
            elif n == 'sfh': o = j.map('rsubh', 2, lambda x, y: y - x, R[A], R[B])
            elif n == 'sfhi': o = j.map('rsubhi', 2, lambda x: I - x, R[A], imm=I)
            elif n == 'cg': o = j.map('carry', 4, lambda x, y: x + y >> 32, R[A], R[B])
            elif n == 'addx': o = j.map('addx', 4, lambda x, y, z: x + y + (z & 1), R[A], R[B], R[T])
            elif n in ('mpy', 'mpyu', 'mpys', 'mpyh', 'mpyhhu', 'mpyhh'):
                f = {'mpy': lambda x, y: sx(x & 65535, 16) * sx(y & 65535, 16), 'mpyu': lambda x, y: (x & 65535) * (y & 65535), 'mpys': lambda x, y: sx(x & 65535, 16) * sx(y & 65535, 16) >> 16, 'mpyh': lambda x, y: (x >> 16) * (y & 65535) << 16, 'mpyhhu': lambda x, y: (x >> 16) * (y >> 16), 'mpyhh': lambda x, y: sx(x >> 16, 16) * sx(y >> 16, 16)}[n]
                o = j.map(n, 4, f, R[A], R[B])
            elif n == 'mpyi': o = j.map('mpy', 4, lambda x: sx(x & 65535, 16) * I, R[A], imm=I)
            elif n == 'mpyui': o = j.map('mpyu', 4, lambda x: (x & 65535) * (I & 65535), R[A], imm=I)
            elif n == 'mpya': o = j.map('mpya', 4, lambda x, y, z: sx(x & 65535, 16) * sx(y & 65535, 16) + z, R[A], R[B], R[C])
            elif n == 'fa': o = j.map('fa', 4, fl(lambda x, y: x + y), R[A], R[B])
            elif n == 'fs': o = j.map('fs', 4, fl(lambda x, y: x - y), R[A], R[B])
            elif n == 'fm': o = j.map('fm', 4, fl(lambda x, y: x * y), R[A], R[B])
            elif n == 'fma': o = j.map('fma', 4, fl(lambda x, y, z: x * y + z), R[A], R[B], R[C])
            elif n == 'fms': o = j.map('fms', 4, fl(lambda x, y, z: x * y - z), R[A], R[B], R[C])
            elif n == 'fnms': o = j.map('fnms', 4, fl(lambda x, y, z: z - x * y), R[A], R[B], R[C])
            elif n == 'frest': o = j.map('rcp_est', 4, fl(lambda x: 1 / x if x else 3.4e38), R[A])
            elif n == 'frsqest': o = j.map('rsqrt_est', 4, fl(lambda x: abs(x) ** -.5 if x else 3.4e38), R[A])
            elif n == 'fi': o = R[B]
            elif n == 'fcgt': o = j.map('fgt', 4, lambda x, y: M32 if f2d(x) > f2d(y) else 0, R[A], R[B])
            elif n == 'fcmgt': o = j.map('fabsgt', 4, lambda x, y: M32 if abs(f2d(x)) > abs(f2d(y)) else 0, R[A], R[B])
            elif n == 'fceq': o = j.map('feq', 4, lambda x, y: M32 if f2d(x) == f2d(y) else 0, R[A], R[B])
            elif n == 'cflts': o = j.map('toint', 4, lambda x: max(-0x80000000, min(0x7FFFFFFF, int(f2d(x) * 2.0 ** (173 - I)))), R[A], imm=173 - I)
            elif n == 'cfltu': o = j.map('touint', 4, lambda x: max(0, min(M32, int(f2d(x) * 2.0 ** (173 - I)))), R[A], imm=173 - I)
            elif n == 'csflt': o = j.map('float', 4, lambda x: d2f(s32(x) * 2.0 ** (I - 155)), R[A], imm=I - 155)
            elif n == 'cuflt': o = j.map('ufloat', 4, lambda x: d2f(x * 2.0 ** (I - 155)), R[A], imm=I - 155)
            elif n == 'and': o = j.bitwise('and', R[A], R[B])
            elif n in ('or', 'xor', 'nor', 'andc', 'orc', 'nand', 'eqv'): o = j.bitwise(n, R[A], R[B])
            elif n in ('andi', 'ori', 'xori'): o = R[A] if n == 'ori' and not I else j.bitwise(n[:-1], R[A], spl(I, 4))
            elif n in ('andhi', 'orhi', 'xorhi'): o = j.bitwise(n[:-2], R[A], spl(I, 2))
            elif n in ('andbi', 'orbi', 'xorbi'): o = j.bitwise(n[:-2], R[A], spl(I, 1))
            elif n == 'cgt': o = j.map('gt', 4, lambda x, y: M32 if s32(x) > s32(y) else 0, R[A], R[B])
            elif n == 'cgti': o = j.map('gt', 4, lambda x: M32 if s32(x) > I else 0, R[A], imm=I)
            elif n == 'clgt': o = j.map('ugt', 4, lambda x, y: M32 if x > y else 0, R[A], R[B])
            elif n == 'clgti': o = j.map('ugt', 4, lambda x: M32 if x > (I & M32) else 0, R[A], imm=I & M32)
            elif n == 'ceq': o = j.map('eq', 4, lambda x, y: M32 if x == y else 0, R[A], R[B])
            elif n == 'ceqi': o = j.map('eq', 4, lambda x: M32 if x == (I & M32) else 0, R[A], imm=I & M32)
            elif n == 'ceqh': o = j.map('eqh', 2, lambda x, y: 65535 if x == y else 0, R[A], R[B])
            elif n == 'ceqhi': o = j.map('eqh', 2, lambda x: 65535 if x == (I & 65535) else 0, R[A], imm=I & 65535)
            elif n == 'ceqbi': o = j.map('eqb', 1, lambda x: 255 if x == (I & 255) else 0, R[A], imm=I & 255)
            elif n == 'clgth': o = j.map('ugth', 2, lambda x, y: 65535 if x > y else 0, R[A], R[B])
            elif n == 'clgthi': o = j.map('ugth', 2, lambda x: 65535 if x > (I & 65535) else 0, R[A], imm=I & 65535)
            elif n == 'cgth': o = j.map('gth', 2, lambda x, y: 65535 if sx(x, 16) > sx(y, 16) else 0, R[A], R[B])
            elif n == 'cgthi': o = j.map('gth', 2, lambda x: 65535 if sx(x, 16) > I else 0, R[A], imm=I)
            elif n == 'clgtb': o = j.map('ugtb', 1, lambda x, y: 255 if x > y else 0, R[A], R[B])
            elif n == 'clgtbi': o = j.map('ugtb', 1, lambda x: 255 if x > (I & 255) else 0, R[A], imm=I & 255)
            elif n == 'cgtb': o = j.map('gtb', 1, lambda x, y: 255 if sx(x, 8) > sx(y, 8) else 0, R[A], R[B])
            elif n == 'cgtbi': o = j.map('gtb', 1, lambda x: 255 if sx(x, 8) > I else 0, R[A], imm=I)
            elif n == 'ceqb': o = j.map('eqb', 1, lambda x, y: 255 if x == y else 0, R[A], R[B])
            elif n == 'rotm': o = j.map('shr', 4, lambda x, y: x >> (-y & 63) if -y & 63 < 32 else 0, R[A], R[B])
            elif n == 'orx': v = 0; v = int.from_bytes(R[A].b[:4], 'big') | int.from_bytes(R[A].b[4:8], 'big') | int.from_bytes(R[A].b[8:12], 'big') | int.from_bytes(R[A].b[12:], 'big'); o = pref(v)
            elif n == 'gbb': v = 0; v = sum((R[A].b[k] & 1) << 15 - k for k in range(16)); o = pref(v)
            elif n == 'gbh': v = sum((R[A].b[k * 2 + 1] & 1) << 7 - k for k in range(8)); o = pref(v)
            elif n == 'cntb': o = Reg(bytes(bin(x).count('1') for x in R[A].b))
            elif n == 'sumb': o = Reg(b''.join(sum(R[B].b[k:k + 4]).to_bytes(2, 'big') + sum(R[A].b[k:k + 4]).to_bytes(2, 'big') for k in range(0, 16, 4)))
            elif n == 'bg': o = j.map('borrow', 4, lambda x, y: 1 if y >= x else 0, R[A], R[B])
            elif n == 'sfx': o = j.map('subx', 4, lambda x, y, z: y - x - (1 - (z & 1)), R[A], R[B], R[T])
            elif n == 'shlh': o = j.map('shlh', 2, lambda x, y: x << (y & 31) if y & 31 < 16 else 0, R[A], R[B])
            elif n == 'rothm': o = j.map('shrh', 2, lambda x, y: x >> (-y & 31) if -y & 31 < 16 else 0, R[A], R[B])
            elif n == 'rotqbybi': o = j.bytes_rot(R[A], w0(B) >> 3 & 15, 'rot')
            elif n == 'rotqmbybi': o = j.bytes_rot(R[A], -(w0(B) >> 3) & 31, 'shr')
            elif n in ('fscrwr', 'mtspr'): pass
            elif n in ('fscrrd', 'mfspr'): o = Reg(bytes(16))
            elif n == 'shli': o = j.shift('shl', 4, R[A], I & 63)
            elif n == 'shlhi': o = j.shift('shl', 2, R[A], I & 31)
            elif n == 'roti': o = j.shift('rol', 4, R[A], I & 31)
            elif n == 'rothi': o = j.shift('rol', 2, R[A], I & 15)
            elif n == 'rotmi': o = j.shift('shr', 4, R[A], -I & 63)
            elif n == 'rothmi': o = j.shift('shr', 2, R[A], -I & 31)
            elif n == 'rotmai': o = j.shift('sar', 4, R[A], -I & 63)
            elif n == 'shl': o = j.map('shl', 4, lambda x, y: x << (y & 63) if y & 63 < 32 else 0, R[A], R[B])
            elif n == 'rot': o = j.map('rol', 4, lambda x, y: x << (y & 31) | x >> 32 - (y & 31), R[A], R[B])
            elif n == 'roth': o = j.map('rolh', 2, lambda x, y: x << (y & 15) | x >> 16 - (y & 15), R[A], R[B])
            elif n == 'rotma': o = j.map('sar', 4, lambda x, y: s32(x) >> min(-y & 63, 31), R[A], R[B])
            elif n == 'rotqbyi': o = j.bytes_rot(R[A], I & 15, 'rot')
            elif n == 'rotqby': o = j.bytes_rot(R[A], w0(B) & 15, 'rot')
            elif n == 'shlqbyi': o = j.bytes_rot(R[A], I & 31, 'shl')
            elif n == 'shlqby': o = j.bytes_rot(R[A], w0(B) & 31, 'shl')
            elif n == 'rotqmbyi': o = j.bytes_rot(R[A], -I & 31, 'shr')
            elif n == 'rotqmby': o = j.bytes_rot(R[A], -w0(B) & 31, 'shr')
            elif n == 'shlqbybi': o = j.bytes_rot(R[A], w0(B) >> 3 & 31, 'shl')
            elif n in ('rotqbii', 'shlqbii', 'rotqmbii', 'rotqbi', 'shlqbi', 'rotqmbi'):
                a = I if n.endswith('ii') else w0(B); v = int.from_bytes(R[A].b, 'big'); s = R[A].s
                q = {'rotqb': v << (a & 7) | v >> 128 - (a & 7), 'shlqb': v << (a & 7), 'rotqmb': v >> (-a & 7)}[n[:-2] if n.endswith('ii') else n[:-1]] & (1 << 128) - 1; b = q.to_bytes(16, 'big')
                o = Reg(b, [(j.y.mk(n, 1, b[k], ('c', a & 7), *[x if x is not None else ('c', R[A].b[z]) for z, x in enumerate(s)], ('c', k)), 0) for k in range(16)]) if s else Reg(b)
            elif n == 'il': o = spl(sx(I, 16), 4)
            elif n == 'ila': o = spl(I, 4)
            elif n == 'ilhu': o = spl(I << 16, 4)
            elif n == 'ilh': o = spl(I, 2)
            elif n == 'iohl': o = j.bitwise('or', R[T], spl(I & 65535, 4))
            elif n == 'fsmbi': o = Reg(bytes(255 if I >> 15 - k & 1 else 0 for k in range(16)))
            elif n == 'fsmb': v = w0(A); o = Reg(bytes(255 if v >> 15 - k & 1 else 0 for k in range(16)))
            elif n == 'fsm': v = w0(A); o = Reg(b''.join((b'\xff' if v >> 3 - k & 1 else b'\0') * 4 for k in range(4)))
            elif n == 'fsmh': v = w0(A); o = Reg(b''.join((b'\xff' if v >> 7 - k & 1 else b'\0') * 2 for k in range(8)))
            elif n == 'gb':
                v = 0
                for k in range(4): v = v << 1 | R[A].b[k * 4 + 3] & 1
                if R[A].s and any(R[A].s[k * 4 + 3] for k in range(4)): j.forks[pc] = j.forks.get(pc, 0) + 1
                o = pref(v)
            elif n == 'xsbh': o = j.map('sext8', 2, lambda x: sx(x & 255, 8), R[A])
            elif n == 'xshw': o = j.map('sext16', 4, lambda x: sx(x & 65535, 16), R[A])
            elif n == 'xswd': o = j.map('sext32', 8, lambda x: sx(x & M32, 32), R[A])
            elif n == 'clz': o = j.map('clz', 4, lambda x: 32 - x.bit_length(), R[A])
            elif n == 'avgb': o = j.map('avgb', 1, lambda x, y: x + y + 1 >> 1, R[A], R[B])
            elif n == 'absdb': o = j.map('absdb', 1, lambda x, y: abs(x - y), R[A], R[B])
            elif n in ('cbd', 'chd', 'cwd', 'cdd', 'cbx', 'chx', 'cwx', 'cdx'):
                z = {'b': 1, 'h': 2, 'w': 4, 'd': 8}[n[1]]; a = w0(A) + (I if n[2] == 'd' else w0(B)) & 15 & -z; b = bytearray(range(16, 32)); src = {1: b'\x03', 2: b'\x02\x03', 4: b'\0\1\2\3', 8: bytes(range(8))}[z]; b[a:a + z] = src; o = Reg(bytes(b))
            elif n == 'br': nx = target(i)
            elif n == 'bra': nx = target(i)
            elif n == 'brsl': o = pref(pc + 4); nx = target(i)
            elif n == 'brasl': o = pref(pc + 4); nx = target(i)
            elif n in ('brz', 'brnz', 'brhz', 'brhnz', 'biz', 'binz', 'bihz', 'bihnz'):
                h = 'h' in n; v = w0(T) & 65535 if h else w0(T); z = n.endswith('nz'); y = R[T].s
                if y and any(y[k] is not None for k in ((2, 3) if h else range(4))): j.forks[pc] = j.forks.get(pc, 0) + 1
                if (v != 0) == z: nx = w0(A) & 0x3FFFC if n[1] == 'i' else target(i)
            elif n == 'bi': nx = w0(A) & 0x3FFFC
            elif n == 'bisl': t = w0(A) & 0x3FFFC; o = pref(pc + 4); nx = t
            elif n == 'wrch':
                v = w0(T); ch = A
                if ch == 21:
                    ls, ea, sz, op = j.mfc.get(16, 0), j.mfc.get(18, 0), j.mfc.get(19, 0), v & 255
                    if op & 0xF8 == 0x20:
                        if op & 4:
                            l = ls
                            for e in range(0, sz, 8): h, a = struct.unpack('>2I', j.ls[(ea & 0x3FFFF) + e:(ea & 0x3FFFF) + e + 8]); j.puts.append((l, a, h & 0x7FFF)); l += (h & 0x7FFF) + 15 & ~15
                        else: j.puts.append((ls & 0x3FFFF, ea, sz))
                    else: j.gets.append((ls & 0x3FFFF, ea, sz, op))
                else: j.mfc[ch] = v
            elif n == 'rdch': o = pref(j.mfc.get(22, 0) if A == 24 else 0)
            elif n == 'rchcnt': o = pref(1 if A != 21 else 16)
            elif n in ('stop', 'stopd', 'iret'): raise Exception('%s at %X' % (n, pc))
            else: raise Exception('instruction %s at %X' % (n, pc))
            if o is not None: R[T] = o
            j.pc = nx
            if not (j.base <= nx < j.base + 0x3C00) and j.base <= pc < j.base + 0x3C00: j.calls.append((nx, w0(3), w0(4), w0(5))) # a function of the job manager: its code is in the snapshot as well
    # ---- printing
    def show(j, a, size, limit=400):
        s = [j.sh.get(a + k) for k in range(size)]; r = Reg(bytes(j.ls[a & ~15:(a & ~15) + 16]), [j.sh.get((a & ~15) + k) for k in range(16)]); v, x = j.lane(r, a & 15, size); return j.text(x if x is not None else ('c', v), limit)
    def text(j, root, limit=400):
        y = j.y; uses = {}; order = []
        def kids(x): return [q for q in y.n[x][1:] if isinstance(q, int) or (isinstance(q, tuple) and len(q) == 2 and isinstance(q[0], int))]
        seen = set(); st = [root] if isinstance(root, int) else []
        while st:
            x = st.pop()
            if x in seen: continue
            seen.add(x)
            for q in kids(x): q = q if isinstance(q, int) else q[0]; uses[q] = uses.get(q, 0) + 1; st.append(q)
        names = {}; lines = []
        def ref(q, hint):
            if isinstance(q, int): return node(q, hint)
            if q[0] == 'c': v = q[1]; return cs(v, hint)
            if q[0] == 'i': return '%d' % q[1]
            if isinstance(q[0], int):
                n, k = q; z = y.size[n]; return node(n, '') if z == 1 else 'b%d(%s)' % (k, node(n, ''))
            return str(q)
        def cs(v, hint):
            if hint == 'f': return '%.9g' % f2d(v)
            return '%d' % sx(v, 32) if v < 4096 or v > 0xFFFFF000 else '0x%X' % v
        def body(x):
            t = y.n[x]; op = t[0]
            if op == 'in': return '%s[%d]' % (t[1], t[2])
            if op == 'at': return '%s@{%s}' % (ref(t[1], ''), ref(t[2], ''))
            if op == 'pack':
                a = t[1:]; lead = 0
                while lead < len(a) and a[lead] == ('c', 0): lead += 1
                r = a[lead:]
                if all(isinstance(q[0], int) and y.n[q[0]][0] == 'in' for q in r):
                    z = [y.n[q[0]] for q in r]
                    if all(z[k][1] == z[0][1] and z[k][2] == z[0][2] + k for k in range(len(z))): return '%s%d[%d]' % (z[0][1], 8 * len(r), z[0][2])
                if len(r) and all(isinstance(q[0], int) and q[0] == r[0][0] and q[1] == r[0][1] + k for k, q in enumerate(r)):
                    z = y.size[r[0][0]]
                    if r[-1][1] == z - 1: return 'lo%d(%s)' % (8 * len(r), node(r[0][0], ''))
                    return '(%s >> %d & 0x%X)' % (node(r[0][0], ''), 8 * (z - 1 - r[-1][1]), (1 << 8 * len(r)) - 1)
                return 'pack(%s)' % ', '.join(ref(q, '') for q in a)
            fl_ = op in ('fa', 'fs', 'fm', 'fma', 'fms', 'fnms', 'fgt', 'feq', 'fabsgt', 'rcp_est', 'rsqrt_est', 'toint', 'touint'); a = [ref(q, 'f' if fl_ else '') for q in t[1:]]
            bi = {'fa': '+', 'fs': '-', 'fm': '*', 'add': '+', 'mpy': '*', 'mpyu': '*u', 'and': '&', 'or': '|', 'xor': '^', 'fgt': '>', 'gt': '>', 'ugt': '>u', 'eq': '==', 'shl': '<<', 'shr': '>>', 'sar': '>>s'}
            if op in bi and len(a) == 2: return '(%s %s %s)' % (a[0], bi[op], a[1])
            if op == 'sub': return '(%s - %s)' % (a[1], a[0])
            if op == 'rsubi': return '(%s - %s)' % (a[1], a[0])
            if op in ('fma', 'mpya'): return '(%s * %s + %s)' % tuple(a)
            if op == 'fms': return '(%s * %s - %s)' % tuple(a)
            if op == 'fnms': return '(%s - %s * %s)' % (a[2], a[0], a[1])
            if op == 'table': return 'table(%s, %s)' % (ref(t[1], ''), t[2][1].hex())
            return '%s(%s)' % (op, ', '.join(a))
        def node(x, hint):
            if x in names: return names[x]
            b = body(x)
            if uses.get(x, 0) > 1 and len(b) > 12:
                names[x] = 't%d' % len(names); lines.append('  %s = %s' % (names[x], b)); return names[x]
            return b
        sys.setrecursionlimit(20000); r = ref(root, '') if isinstance(root, tuple) else node(root, '')
        return '\n'.join(lines[:limit] + ['  = ' + r])
def sets(cmdbytes): # buffer sets of a command list: {set: (ls, size of a buffer, number)}
    r = {}
    for c in range(0, len(cmdbytes) - 7, 8):
        v = struct.unpack_from('>Q', cmdbytes, c)[0]; t = v >> 41 & 7
        if t == 1: r[v >> 37 & 15] = ((v >> 24 & 255) << 10, (v >> 16 & 255) << 10, v >> 8 & 127)
        if t == 5: break
    return r
