# ssa.py PROG DUMP CNT START.. : function-level decompiler in SSA form
import sys, struct, re, functools
sys.path.insert(0, __import__('os').environ['CODE']+'/tools/spurecomp'); sys.dont_write_bytecode = True
sys.setrecursionlimit(200000)
from spu_isa import *
G = __import__('os').environ['CODE']+'/generated/spu/'
M32 = 0xffffffff
def s32(w): w &= M32; return w - (1 << 32) if w >> 31 else w
class N:
    __slots__ = ('op', 'a', 'uses', 'name', 'bl', 'ep', 'phi', 'id', 'printed')
    cnt = 0
    def __init__(s, op, *a): s.op = op; s.a = list(a); s.uses = 0; s.name = None; s.bl = None; s.ep = 0; s.printed = False; N.cnt += 1; s.id = N.cnt
class Prog:
    def __init__(s, prog, dump, cnt):
        s.name = prog; s.ro = {'elf09': (0x1c320, 0x1c700), 'elf11': (0,0), 'elf20': (0xee00,0x16210), 'wws02': (0xfe80, 0x10100)}.get(prog, (0,0)); s.ls = open(dump, 'rb').read()[:0x40000]
        s.fn = sorted({int(x, 16) for x in re.findall(r'uint32_t f_([0-9a-f]+)\(SpuContext& c, uint8_t\* ls, uint32_t pc\);', open(G + prog + '.h').read())} ); s.switch = {}
        s.c = {}
        for l in open(cnt): a, n, j = l.split(); s.c[int(a, 16)] = (int(n), int(j))
        s.end = {a: b for a, b in zip(s.fn, s.fn[1:] + [max(s.c) + 4])}
        s.ins = {}
        for a in s.fn:
            for pc in range(a, s.end[a], 4): s.ins[pc] = decode(struct.unpack_from('>I', s.ls, pc)[0], pc)
        s.tab={}
        for pc, i in list(s.ins.items()):
            if i is not None and i.name == 'bi' and i.ra:
                for q in range(pc - 4, pc - 80, -4):
                    j = s.ins.get(q)
                    if j is not None and i.ra in defs(j):
                        if j.name == 'ila' and j.imm in s.ins: s.switch[pc] = [j.imm]
                        break
        s.live = {f: set() for f in s.fn}; s.ret = {f: set() for f in s.fn}; s.analyse()
    def blocks(s, f):
        e = s.end[f]; lead = {f} | {x for x in s.extra.get(f, ()) if f <= x < e}
        for pc in range(f, e, 4):
            i = s.ins[pc]
            if i is None: continue
            n = i.name; t = target(i)
            if t is not None and n not in ('brsl', 'brasl'):
                if f <= t < e: lead.add(t)
            if pc in s.switch: lead |= {x for x in s.switch[pc] if f <= x < e}
            if n in COND_BR or n in IND_COND or n in ('br', 'bra', 'bi', 'iret', 'stop'): lead.add(pc + 4)
        lead = sorted(x for x in lead if x < e); out = {}
        for a, b in zip(lead, lead[1:] + [e]): out[a] = list(range(a, b, 4))
        return out
    def succ(s, f, B, b):
        i = s.ins[B[b][-1]]; e = s.end[f]
        if i is None: return []
        n = i.name; t = target(i); nx = B[b][-1] + 4; o = []
        if n in ('br', 'bra'): return [t] if t in B else []
        if n in COND_BR: return ([t] if t in B else []) + ([nx] if nx in B else [])
        if n in IND_COND: return [nx] if nx in B else []
        if n in ('bi', 'iret'): 
            return s.switch.get(B[b][-1], []) if hasattr(s, 'switch') else []
        return [nx] if nx in B else []
    def analyse(s):
        s.mid = set(); s.cont = lambda a: max([x for x in s.fn if x <= a] or [0]); s.IN = IN = {}
        tails = {target(i) for i in s.ins.values() if i is not None and target(i) is not None and i.name not in ('brsl', 'brasl')}
        s.extra = {}
        for t in tails: s.extra.setdefault(s.cont(t), set()).add(t)
        s.B = {f: s.blocks(f) for f in s.fn}; ch = True
        VOL = set(range(2, 80)); FULL = set(range(3, 80))
        def callee(i): return target(i) if i.name in ('brsl', 'brasl') else None
        while ch:
            ch = False
            for f in reversed(s.fn):
                B = s.B[f]; again = True
                while again:
                    again = False
                    for b in sorted(B, reverse=True):
                        o = set(); i = s.ins[B[b][-1]]
                        for x in s.succ(f, B, b): o |= IN.get((f, x), set())
                        if i is not None:
                            t = target(i)
                            if i.name in ('br', 'bra') and t not in B or i.name in COND_BR and t not in B:
                                o |= s.live[t] if t in s.live else IN.get((s.cont(t), t), set()) - {0, 1}
                                if t not in s.live: s.mid.add(t)
                                if t in s.ret and not s.ret[f] <= s.ret[t]: s.ret[t] |= s.ret[f]; ch = True
                            if i.name == 'bi' and i.ra == 0 or i.name in IND_COND and i.ra == 0: o |= s.ret[f]
                            elif i.name in ('bi',) and i.ra != 0 : o |= set(range(3, 10))
                        l = set(o)
                        for pc in reversed(B[b]):
                            j = s.ins[pc]
                            if j is None: continue
                            if j.name in ('brsl', 'brasl', 'bisl'):
                                t = callee(j)
                                if t in s.ret:
                                    r = l & FULL
                                    if not r <= s.ret[t]: s.ret[t] |= r; ch = True
                                l -= VOL; l |= s.live.get(t, set()) if t in s.live else set(range(3, 8))
                                if j.name == 'bisl': l.add(j.ra)
                                continue
                            l -= set(defs(j)); l |= set(uses(j))
                        if l != IN.get((f, b)): IN[(f, b)] = l; again = True
                n = {r for r in IN[(f, f)] if 3 <= r < 80}
                if n != s.live[f]: s.live[f] = n; ch = True

        for t in list(s.mid):
            c = s.cont(t)
            if c and t in s.B[c]: s.B[t] = s.B[c]; s.live[t] = {r for r in IN.get((c, t), set()) if r not in (0, 1)}; s.ret[t] = s.ret[c]; s.end[t] = s.end[c]
            else: s.mid.discard(t)
CONST_OPS = {}
def C(*w): n = N('const'); w = [x & M32 for x in w]; n.a = [tuple(w if len(w) == 4 else w * 4)]; return n
def isc(n): return n.op == 'const' and len(set(n.a[0])) == 1
def cv(n): return n.a[0][0]
def base(n):
    o = 0
    while n.op == 'ai': o += n.a[1]; n = n.a[0]
    return n, o
def key(n):  # structural key for small address expressions
    if n.op == 'const': return ('c',) + n.a[0]
    if n.op == 'ai': b, o = base(n); return ('ai', key(b), o)
    if n.op == 'add': return ('add', frozenset((key(n.a[0]), key(n.a[1]))))
    if n.op == 'shl': return ('shl', key(n.a[0]), n.a[1])
    if n.op in ('and', ) : return (n.op, frozenset((key(n.a[0]), key(n.a[1]))))
    return id(n)
def split(n):  # (key of base, offset)
    b, o = base(n)
    if b.op == 'add':
        for x, y in ((0, 1), (1, 0)):
            if b.a[y].op == 'const' and isc(b.a[y]): b2, o2 = base(b.a[x]); return key(b2), o + o2 + s32(cv(b.a[y]))
        b1, o1 = base(b.a[0]); b2, o2 = base(b.a[1]); return ('add', frozenset((key(b1), key(b2)))), o + o1 + o2
    if b.op == 'const': return 'abs', o + s32(cv(b))
    return key(b), o
def add(x, y):
    if isc(x) and x.op == 'const': x, y = y, x
    if y.op == 'const' and isc(y): return addi(x, s32(cv(y)))
    m = mulmatch(x, y)
    if m: return m
    return N('add', x, y)
def mulmatch(x, y):
    # mpyh(a,b)+mpyh(b,a)+mpyu(a,b)
    def parts(n): return parts(n.a[0]) + parts(n.a[1]) if n.op == 'add' and all(q.op in ('add', 'mpyh', 'mpyu') for q in n.a) else [n]
    p = parts(x) + parts(y); u = [q for q in p if q.op == 'mpyu']; h = [q for q in p if q.op == 'mpyh']
    if len(p) == 3 and len(u) == 1 and len(h) == 2:
        a, b = u[0].a
        if {(id(q.a[0]), id(q.a[1])) for q in h} == {(id(a), id(b)), (id(b), id(a))}: return N('mul', a, b)
    if len(p) == 2 and len(u) == 1 and len(h) == 1:
        a, b = u[0].a
        for a, b in ((a, b), (b, a)):
            if isc(b) and cv(b) < 65536 and h[0].a[0] is a and h[0].a[1] is b: return N('mul', a, b)
def addi(x, k):
    if k == 0: return x
    if x.op == 'const': return C(*[w + k for w in x.a[0]])
    if x.op == 'ai':
        k += x.a[1]; x = x.a[0]
        if k == 0: return x
    return N('ai', x, k)
def rot(q, b, k=None):  # rotate left q by (b + k) bytes; b None: by k
    if b is None:
        k %= 16
        if k == 0: return q
        if q.op == 'const': 
            B = b''.join(w.to_bytes(4, 'big') for w in q.a[0]); B = B[k:] + B[:k]; return C(*[int.from_bytes(B[i:i + 4], 'big') for i in range(0, 16, 4)])
        if q.op == 'ld': return N('w', q.a[0], (k - split(q.a[0])[1]) % 16, q)
        if q.op == 'w' : return rot(q.a[2], None, k + q.a[1]) if q.a[2].op == 'ld' else N('rotk', q, k)
        if q.op == 'rotk': return rot(q.a[0], None, k + q.a[1])
        if q.op == 'splat': return q
        return N('rotk', q, k)
    kb, ob = split(b); ob += k or 0
    if kb == 'abs': return rot(q, None, ob)
    while q.op == 'ins':
        ka, oa = split(q.a[2])
        if ka != kb: break
        d = (ob - oa) % 16; sz = q.a[3]
        if sz == 4 and d == 0: return q.a[0]
        if sz == 2 and d == 14: return N('and', q.a[0], C(0xffff))   # low half shows v's low half (upper bits differ)
        if sz == 1 and d == 13: return N('and', q.a[0], C(0xff))
        if sz == 4 and 0 < d <= 12 or sz == 4 and d == 4: q = q.a[1]; continue
        if sz == 4 and d == 14: q = q.a[1]; continue
        break
    if q.op == 'ld':
        ka, oa = split(q.a[0])
        if ka == kb: return N('w', q.a[0], (ob - oa) % 16, q)
    if q.op == 'const' and isc(q): return q
    return N('rot', q, addi(b, k or 0))
BIN = {'and': '&', 'or': '|', 'xor': '^', 'ceq': '==', 'cgt': '>s', 'clgt': '>u', 'fcgt': '>.', 'fceq': '==.', 'fcmgt': '|>|.', 'fceq': '==.', 'mpyu': '*uu', 'mpy': '*ss', 'mul': '*', 'fa': '+.', 'fs': '-.', 'fm': '*.', 'add': '+', 'andc': '&~', 'orc': '|~', 'ceqh': '==h', 'clgth': '>uh', 'cgth': '>sh', 'ceqb': '==b', 'clgtb': '>ub', 'cgtb': '>sb', 'ah': '+h', 'mpyh': '*hh'}
FOLD = {'and': lambda x, y: x & y, 'or': lambda x, y: x | y, 'xor': lambda x, y: x ^ y}
def fl(w): return struct.unpack('>f', struct.pack('>I', w))[0]
def cst(w):
    s = s32(w)
    if -65536 < s < 0x40000: return str(s) if abs(s) < 10 else hex(s)
    f = fl(w)
    if 1e-6 < abs(f) < 1e7 and (w & 0xfff) == 0 or 1e-4 < abs(f) < 1e5 and 0x30000000 < (w & 0x7fffffff) < 0x4B000000: return f'{f:.9g}f'
    return '0x%X' % w
def shufname(m):
    b = [w >> s & 255 for w in m for s in (24, 16, 8, 0)]; r = []
    for i in range(0, 16, 4):
        q = b[i:i + 4]
        if q[0] < 32 and q[0] % 4 == 0 and q == [q[0] + k for k in range(4)]: r.append(('xyzw' if q[0] < 16 else 'XYZW')[q[0] % 16 // 4])
        elif all(x == 0x80 for x in q): r.append('0')
        else: r.append(''.join('%02X' % x for x in q))
    return ''.join(r) if all(len(x) == 1 for x in r) else ' '.join(r)
AREAS=[('was',0x24f80,384),('is',0x25100,384),('obj',0x25280,0x280),('eff',0x25500,0xd50),('est',0x26280,0x500),('em',0x26780,0x1020),('par',0x27800,0xa0),('list',0x24900,64),('spots',0x24280,0x600),('snd',0x27920,32)]
def area(x):
    for n,a,l in AREAS:
        if a<=x<a+l: return f'{n}+{x-a:X}'
    return hex(x)
class Fn:
    def __init__(s, P, f, rename=None):
        s.P, s.f = P, f; s.B = P.B[f]; s.pred = {b: [] for b in s.B}; s.names = rename or {}
        for b in s.B:
            for x in P.succ(f, s.B, b): s.pred[x].append(b)
        # reachable only
        seen = set(); st = [f]
        while st:
            b = st.pop()
            if b in seen: continue
            seen.add(b); st += P.succ(f, s.B, b)
        s.order = [b for b in sorted(s.B) if b in seen]
        for b in s.order: s.pred[b] = [p for p in s.pred[b] if p in seen]
        s.cur = {b: {} for b in s.order}; s.sealed = set(); s.inc = {b: {} for b in s.order}; s.done = set(); s.eff = {b: [] for b in s.order}; s.phis = {b: [] for b in s.order}; s.term = {}; s.repl = {}
        for b in s.order:
            s.try_seal(); s.build(b); s.done.add(b)
        s.try_seal(); s.resolve(); s.count()
    def try_seal(s):
        for b in s.order:
            if b not in s.sealed and all(p in s.done for p in s.pred[b]):
                s.sealed.add(b)
                for r, phi in list(s.inc[b].items()): s.fill(phi, r, b)
    def res(s, n):
        while n.id in s.repl: n = s.repl[n.id]
        return n
    def read(s, r, b):
        if r in s.cur[b]: return s.res(s.cur[b][r])
        if b == s.f and not s.pred[b]: v = N('arg', f'r{r}'); 
        elif b not in s.sealed: v = N('phi', r, b); s.inc[b][r] = v; s.phis[b].append(v)
        elif len(s.pred[b]) == 1: v = s.read(r, s.pred[b][0])
        else:
            v = N('phi', r, b); s.cur[b][r] = v; s.phis[b].append(v); v = s.fill(v, r, b)
        s.cur[b][r] = v; return v
    def fill(s, phi, r, b):
        ops = [s.read(r, p) for p in s.pred[b]]
        if b == s.f: ops.append(N('arg', f'r{r}'))
        phi.a = [r, b, ops]; return s.triv(phi)
    def triv(s, phi):
        same = None
        for o in phi.a[2]:
            o = s.res(o)
            if o is phi or o is same: continue
            if same is not None:
                if same.op == 'const' and o.op == 'const' and same.a == o.a: continue
                return phi
            same = o
        if same is None: same = N('undef')
        s.repl[phi.id] = same; return same
    def build(s, b):
        P = s.P; E = s.eff[b]; ep = [0]
        def R(r): return s.read(r, b)
        def W(r, v): s.cur[b][r] = v
        mfc = {}
        for pc in s.B[b]:
            i = P.ins[pc]
            if i is None: E.append(('text', f'?? {pc:05X}')); continue
            n = i.name
            if n in ('stop', 'stopd'): E.append(('text', f'stop {i.imm:x}')); continue
            if n in NO_EFFECT: continue
            v = None; ra = i.ra; rb = i.rb
            if n == 'il': v = C(_sx16(i.imm))
            elif n == 'ila': v = C(i.imm)
            elif n == 'ilhu': v = C(i.imm << 16)
            elif n == 'ilh': v = C(i.imm << 16 | i.imm)
            elif n == 'iohl': o = R(i.rt); v = C(*[w | i.imm for w in o.a[0]]) if o.op == 'const' else N('or', o, C(i.imm))
            elif n == 'fsmbi': by = [255 * (i.imm >> 15 - k & 1) for k in range(16)]; v = C(*[int.from_bytes(bytes(by[k:k + 4]), 'big') for k in range(0, 16, 4)])
            elif n == 'ai': v = addi(R(ra), i.imm)
            elif n == 'a': v = add(R(ra), R(rb))
            elif n == 'sf': 
                x, y = R(ra), R(rb); v = addi(y, -s32(cv(x))) if isc(x) and abs(s32(cv(x))) < 0x40000 else N('sub', y, x)
            elif n == 'sfi':
                x = R(ra); v = C(*[i.imm - w for w in x.a[0]]) if x.op == 'const' else N('sub', C(i.imm), x)
            elif n == 'ori' and i.imm == 0 or n in ('rotqbyi', 'shlqbyi', 'shli', 'roti', 'rotqmbyi') and i.imm & 63 == 0: v = R(ra)
            elif n in ('andi', 'ori', 'xori', 'andbi', 'orbi', 'xorbi', 'andhi', 'orhi', 'xorhi'):
                k = i.imm & M32; m = n[:-1]
                if n.endswith('bi'): k = (i.imm & 255) * 0x01010101; m = n[:-2]
                elif n.endswith('hi'): k = (i.imm & 0xffff) * 0x10001; m = n[:-2]
                v = s.logic(m, R(ra), C(k))
            elif n in ('and', 'or', 'xor'): v = s.logic(n, R(ra), R(rb))
            elif n in ('andc', 'orc', 'nor', 'nand', 'eqv'): v = N(n, R(ra), R(rb)) if n in BIN else N('nor' if n == 'nor' else n, R(ra), R(rb))
            elif n in ('ceqi', 'cgti', 'clgti', 'ceqhi', 'cgthi', 'clgthi', 'ceqbi', 'cgtbi', 'clgtbi'): v = N(n[:-1], R(ra), C(i.imm if n[-2] not in 'hb' or n[-2] == 'b' and n[:-1] in ('ceqb',) and False else i.imm))
            elif n in ('ceq', 'cgt', 'clgt', 'ceqh', 'cgth', 'clgth', 'ceqb', 'cgtb', 'clgtb', 'fcgt', 'fceq', 'fcmgt', 'fcmeq', 'fa', 'fs', 'fm', 'mpyu', 'mpy', 'mpyh', 'ah'): v = N(n, R(ra), R(rb))
            elif n in ('mpyi', 'mpyui'): v = N('mpy' if n == 'mpyi' else 'mpyu', R(ra), C(i.imm))
            elif n == 'mpya': v = N('mpya', R(ra), R(rb), R(i.rc))
            elif n in ('fma', 'fms', 'fnms'): v = N(n, R(ra), R(rb), R(i.rc))
            elif n == 'selb': v = N('sel', R(i.rc), R(rb), R(ra))
            elif n == 'fi':
                x, y = R(ra), R(rb); v = N('recip', x) if y.op == 'frest' and y.a[0] is x else N('rsqrt', x) if y.op == 'frsqest' and y.a[0] is x else N('fi', x, y)
            elif n == 'shli': x = R(ra); v = C(*[w << i.imm for w in x.a[0]]) if x.op == 'const' else N('shl', x, i.imm & 63)
            elif n == 'rotmi': x = R(ra); k = -i.imm & 63; v = C(*[w >> k for w in x.a[0]]) if x.op == 'const' else N('shr', x, k)
            elif n == 'rotmai': v = N('sar', R(ra), -i.imm & 63)
            elif n in ('rothmi',): v = N('shrh', R(ra), -i.imm & 31)
            elif n in ('rotmahi',): v = N('sarh', R(ra), -i.imm & 31)
            elif n == 'roti': v = N('rol', R(ra), i.imm & 31)
            elif n == 'rotqbyi': v = rot(R(ra), None, i.imm & 15)
            elif n == 'shlqbyi' and i.imm & 31 < 16: 
                x = R(ra); v = rot(x, None, i.imm & 15) if x.op in ('ld', 'w', 'splat') else N('shlq', x, i.imm & 31)
            elif n == 'rotqby': 
                x, y = R(ra), R(rb); v = rot(x, y)
            elif n in ('cwd', 'chd', 'cbd', 'cdd'): v = N('mask', addi(R(ra), i.imm - 128 if i.imm > 63 else i.imm), {'b': 1, 'h': 2, 'w': 4, 'd': 8}[n[1]])
            elif n in ('cwx', 'chx', 'cbx', 'cdx'): v = N('mask', add(R(ra), R(rb)), {'b': 1, 'h': 2, 'w': 4, 'd': 8}[n[1]])
            elif n == 'shufb':
                m = R(i.rc); x, y = R(ra), R(rb)
                if m.op == 'mask': v = N('ins', x, y, m.a[0], m.a[1])
                elif m.op == 'const' and len(set(m.a[0])) == 1 and m.a[0][0] in (0x00010203, 0x04050607, 0x08090a0b, 0x0c0d0e0f): 
                    k = m.a[0][0] >> 26 & 3; w = rot(x, None, k * 4); v = C(w.a[0][0]) if w.op == 'const' else w if w.op == 'splat' else N('splat', w)
                elif m.op == 'const': v = N('shuf', x, y, m)
                else: v = N('shufv', x, y, m)
            elif n in ('lqd', 'lqx', 'lqa', 'lqr'):
                A = addi(R(ra), i.imm * 16) if n == 'lqd' else add(R(ra), R(rb)) if n == 'lqx' else C(absaddr(i) if n == 'lqa' else pcrel(i))
                v = None
                ks = split(A)
                if A.op == 'const' and P.ro[0] <= cv(A) < P.ro[1]: W(i.rt, C(*struct.unpack_from('>4I', P.ls, cv(A) & ~15))); continue
                for e in reversed(E):  # forward within the block
                    if e[0] == 'st' :
                        if split(e[1]) == ks: v = e[2]
                        elif split(e[1])[0] == ks[0] and abs(split(e[1])[1] - ks[1]) >= 16: continue
                        elif {ks[0], split(e[1])[0]} & {('sp',)}: pass
                    if e[0] in ('st', 'call'): break
                if v is None: v = N('ld', A); v.bl = b; v.ep = len(E); E.append(('ld', v))
            elif n in STORES:
                A = addi(R(ra), i.imm * 16) if n == 'stqd' else add(R(ra), R(rb)) if n == 'stqx' else C(absaddr(i) if n == 'stqa' else pcrel(i))
                E.append(('st', A, R(i.rt), pc)); continue
            elif n == 'rdch': v = N('rdch', i.ra, pc); E.append(('eff', v))
            elif n == 'rchcnt': v = N('rchcnt', i.ra, pc); E.append(('eff', v))
            elif n == 'wrch':
                if 16 <= i.ra <= 21:
                    mfc[i.ra] = R(i.rt)
                    if i.ra == 21: E.append(('mfc', dict(mfc), pc))
                else: E.append(('wrch', i.ra, R(i.rt)))
                continue
            elif n in ('brsl', 'brasl', 'bisl'):
                t = target(i) if n != 'bisl' else None; L = sorted(P.live[t]) if t in P.live else list(range(3, 8))
                if n == 'bisl' and R(ra).op == 'const': pass
                cl = N('call', t if n != 'bisl' else R(ra), [R(r) for r in L], L, pc); E.append(('call', cl))
                for r in range(2, 80): W(r, N('ret', cl, r))
                W(0, C(pc + 4)); continue
            elif n in COND_BR: s.term[b] = ('if', n in ('brz', 'brhz'), 'h' if 'h' in n else '', R(i.rt), target(i)); continue
            elif n in IND_COND: s.term[b] = ('ifret', n in ('biz', 'bihz'), 'h' if 'h' in n else '', R(i.rt), R(ra), [R(r) for r in sorted(P.ret[s.f])]); continue
            elif n in ('br', 'bra'):
                t = target(i); s.term[b] = ('goto', t) if t in s.B else ('tail', t, [R(r) for r in sorted(P.live.get(t, []))]); continue
            elif n == 'bi':
                if pc in P.switch and pc not in P.tab: s.term[b] = ('goto', P.switch[pc][0]); continue
                s.term[b] = ('ret', [R(r) for r in sorted(P.ret[s.f])]) if i.ra == 0 else ('jump', R(ra)); continue
            elif n in NO_DEF: E.append(('text', text(i))); continue
            elif n in RA_ONLY: v = N(n, R(ra))
            elif i.form in ('ri7', 'ri10', 'ri8'): v = N(n, R(ra), i.imm)
            elif i.form == 'rr': v = N({'shl':'shlv'}.get(n,n), R(ra), R(rb), *([R(i.rt)] if n in RT_READ else []))
            else: v = N(n, R(ra), R(rb), R(i.rc))
            if v.bl is None: v.bl = b
            W(i.rt, v)
        if b not in s.term:
            nx = s.B[b][-1] + 4; s.term[b] = ('fall', nx)
    def logic(s, op, x, y):
        if x.op == 'const' and y.op != 'const': x, y = y, x
        if x.op == 'const' and y.op == 'const': return C(*[FOLD[op](p, q) for p, q in zip(x.a[0], y.a[0])])
        if op == 'or' and x is y: return x
        if op == 'or' and y.op == 'const' and not any(y.a[0]): return x
        if op == 'and' and isc(y) and y.op == 'const':
            k = cv(y)
            if x.op == 'w' and k == 0xffff: return N('hh', x.a[0], (x.a[1] + 2) % 16)
            if x.op == 'w' and k == 0xff: return N('bb', x.a[0], (x.a[1] + 3) % 16)
            if x.op == 'ld' and k == 0xffff: return N('hh', x.a[0], 2)
            if x.op == 'ld' and k == 0xff: return N('bb', x.a[0], 3)
            if x.op == 'and' and isc(x.a[1]): return s.logic('and', x.a[0], C(k & cv(x.a[1])))
        return N(op, x, y)
    # ---- after the build
    def kids(s, n):
        for x in n.a:
            if isinstance(x, N): yield x
            elif isinstance(x, list):
                for y in x:
                    if isinstance(y, N): yield y
    def fixup(s, n, seen):
        if n.id in seen: return
        seen.add(n.id)
        for k, x in enumerate(n.a):
            if isinstance(x, N): n.a[k] = s.res(x); s.fixup(n.a[k], seen)
            elif isinstance(x, list):
                for q, y in enumerate(x):
                    if isinstance(y, N): x[q] = s.res(y); s.fixup(x[q], seen)
    def roots(s):
        for b in s.order:
            for e in s.eff[b]:
                if e[0] == 'st': yield e[1]; yield e[2]
                elif e[0] in ('call', 'eff'): yield e[1]
                elif e[0] == 'mfc': yield from e[1].values()
                elif e[0] == 'wrch': yield e[2]
            t = s.term[b]
            for x in t[1:]:
                if isinstance(x, N): yield x
                elif isinstance(x, list): yield from x
    def resolve(s):
        for _ in range(30):  # trivial phis that came to be
            n0 = len(s.repl); seen = set()
            for b in s.order:
                s.eff[b] = [tuple(s.res(x) if isinstance(x, N) else {k: s.res(v) for k, v in x.items()} if isinstance(x, dict) else x for x in e) for e in s.eff[b]]
                s.term[b] = tuple(s.res(x) if isinstance(x, N) else [s.res(y) for y in x] if isinstance(x, list) else x for x in s.term[b])
            for r in list(s.roots()): s.fixup(r, seen)
            for b in s.order:
                for p in s.phis[b]:
                    if p.id not in s.repl and isinstance(p.a[-1], list): p.a[2] = [s.res(o) for o in p.a[2]]; s.triv(p)
            if len(s.repl) == n0: break
        # late simplification
        for n in s.all():
            if n.op == 'rot': 
                m = rot(n.a[0], n.a[1])
                if m.op != 'rot': n.op, n.a = m.op, m.a
            if n.op == 'shufv' and n.a[2].op == 'const':
                m = n.a[2].a[0]
                if len(set(m)) == 1 and m[0] in (0x00010203, 0x04050607, 0x08090a0b, 0x0c0d0e0f): n.op = 'splat'; n.a = [rot(n.a[0], None, (m[0] >> 26 & 3) * 4)]
                else: n.op = 'shuf'
            if n.op == 'shufv' and n.a[2].op == 'mask': n.op = 'ins'; n.a = [n.a[0], n.a[1], n.a[2].a[0], n.a[2].a[1]]
            if n.op == 'and' and n.a[0].op in ('w', 'ld') and n.a[1].op == 'const' and isc(n.a[1]):
                m = s.logic('and', n.a[0], n.a[1]); n.op, n.a = m.op, m.a
    def all(s):
        seen = {}; st = list(s.roots())
        while st:
            n = st.pop()
            if n.id in seen: continue
            seen[n.id] = n; st += list(s.kids(n))
        return list(seen.values())
    def count(s):
        for n in s.all():
            for x in s.kids(n): x.uses += 1
        for r in s.roots(): r.uses += 1
        s.used = {n.id for n in s.all()}
    # ---- print
    def P_(s, n, top=False):
        if n.name and not top: return n.name
        if s.dry: return 'x'
        o, a = n.op, n.a; f = s.P_
        if o == 'arg': return s.names.get(a[0], a[0])
        if o == 'const' and 0x24280 <= a[0][0] < 0x278A0: return '&'+area(a[0][0])
        if o == 'const': return cst(a[0][0]) if len(set(a[0])) == 1 else '(' + ','.join(cst(x) for x in a[0]) + ')'
        if o == 'undef': return 'undef'
        if o == 'ai': return f'({f(a[0])}{"+" if a[1] >= 0 else "-"}{cst(abs(a[1]))})'
        if o == 'ld':
            b, k = base(a[0]); return f'q[{s.A(addi(a[0], -(k % 16)))}]' if k % 16 and b.op in ('arg', 'const') else f'q[{s.A(a[0])}]'
        if o == 'w': return f'H[{s.A(a[0])}]' if a[1] == 14 else f'B[{s.A(a[0])}]' if a[1] == 13 else f'w[{s.A(a[0], a[1])}]'
        if o == 'hh': return f'h[{s.A(a[0], a[1])}]'
        if o == 'bb': return f'b[{s.A(a[0], a[1])}]'
        if o in BIN and len(a) == 2: return f'({f(a[0])} {BIN[o]} {f(a[1])})'
        if o == 'shl': return f'({f(a[0])}<<{a[1]})'
        if o == 'shr': return f'({f(a[0])}>>{a[1]})'
        if o == 'sar': return f'({f(a[0])}>>s{a[1]})'
        if o == 'sub': return f'({f(a[0])} - {f(a[1])})'
        if o == 'sel': return f'({f(a[0])} ? {f(a[1])} : {f(a[2])})'
        if o == 'fma': return f'({f(a[0])}*{f(a[1])} +. {f(a[2])})'
        if o == 'fms': return f'({f(a[0])}*{f(a[1])} -. {f(a[2])})'
        if o == 'fnms': return f'({f(a[2])} -. {f(a[0])}*{f(a[1])})'
        if o == 'splat': return f'{f(a[0])}.xxxx'
        if o == 'rotk': return f'{f(a[0])}.{"xyzw"[a[1] // 4]}' if a[1] % 4 == 0 else f'rot({f(a[0])},{a[1]})'
        if o == 'shlq': return f'{f(a[0])}.{"xyzw"[a[1] // 4]}~' if a[1] % 4 == 0 else f'shlq({f(a[0])},{a[1]})'
        if o == 'shuf': return f'shuf({f(a[0])}, {f(a[1])}, {shufname(a[2].a[0])})'
        if o == 'ins' and a[3] == 4 and not n.name and base(a[2])[0].op == 'arg' and base(a[2])[0].a[0] == 'r1': 
            L = [None] * 4; q = n
            while q.op == 'ins' and q.a[3] == 4 and (q is n or not q.name) and base(q.a[2])[0].op == 'arg' and base(q.a[2])[0].a[0] == 'r1':
                k = base(q.a[2])[1] % 16 // 4
                if L[k] is None: L[k] = q.a[0]
                q = q.a[1]
            return '{' + ', '.join(f(x) if x is not None else '-' for x in L) + ('' if all(x is not None for x in L) else ' | ' + f(q)) + '}'
        if o == 'ins': return f'ins{a[3]}({f(a[1])}, @{s.A(a[2])} = {f(a[0])})'
        if o == 'ret': return f'{f(a[0])}' + ('' if a[1] == 3 else f'.r{a[1]}')
        if o == 'call': t = a[0]; return ('F_%05X' % t if isinstance(t, int) else '(*' + f(t) + ')') + '(' + ', '.join(f(x) for x in a[1]) + ')'
        if o == 'phi': return f'phi{n.id}'
        if o in ('rdch', 'rchcnt'): return f'{o}({a[0]})'
        return f'{o}({", ".join(f(x) if isinstance(x, N) else cst(x & M32) for x in a)})'
    def A(s, n, k=0):
        b, o = base(n)
        if b.op == 'const': return area(cv(b) + o + k)
        if k > 15 or k < 0: k %= 16
        # field k bytes on, wrapping
        t = s.P_(b)
        if b.op == 'add' and not b.name: t = t[1:-1]
        o += k
        return t + (f'+{cst(o)}' if o > 0 else f'-{cst(-o)}' if o < 0 else '')
    def run(s, out=print):
        s.fixed = {}; s.dry = True; s.pass_(lambda x: 0); s.dry = False
        for n in s.all(): n.printed = False; s.fixed[n.id] = n.name
        for b in s.order:
            for p in s.phis[b]: s.fixed[p.id] = p.name
        s.pass_(out)
    def pass_(s, out):
        P = s.P; vn = [0]; f = s.f
        def nm(n, pre='v'):
            if s.fixed.get(n.id): n.name = s.fixed[n.id]; return
            vn[0] += 1; n.name = f'{pre}{vn[0]}'
        # decide names: phi: always; loads: if used more than once or an effect lies between; others when used more than once and not trivial
        for b in s.order:
            for p in s.phis[b]:
                if p.id in s.used and p.id not in s.repl: nm(p, 'p')
        users = {}
        for n in s.all():
            for x in s.kids(n): users.setdefault(x.id, []).append(n)
        out(f'==== {f:05X} ({", ".join("r%d" % r for r in sorted(P.live[f]))}) returns {",".join("r%d" % r for r in sorted(P.ret[f]))}  x{P.c.get(f, (0, 0))[0]}')
        sp = None
        lastc = None
        for b in s.order:
            c = P.c.get(b, (0, 0))[0]; pr = s.pred[b]
            simple = len(pr) == 1 and pr[0] == s.order[s.order.index(b) - 1] if b != f else False
            out(f'-- {b:05X}{"" if simple else " <- " + ",".join("%05X" % p for p in pr)}  x{c}')
            for p in s.phis[b]:
                if p.name: out(f'   {p.name} = phi(' + ', '.join(('' if len(set(map(id, p.a[2]))) == 0 else '%05X:' % q) + s.P_(o) for q, o in zip(s.pred[b], p.a[2])) + ')')
            def emit(n):
                if n.printed or n.op == 'phi': return
                n.printed = True
                for x in s.kids(n):
                    emit(x)
                if n.op in ('const', 'arg', 'undef', 'call', 'ret', 'phi', 'mask', 'rdch', 'rchcnt'): return
                if n.name and not s.fixed.get(n.id): return
                if s.fixed.get(n.id): out(f'   {n.name} = {s.P_(n, True)}'); return
                if n.op == 'ai' : return
                if n.uses > 1 and n.id in s.used:
                    if n.op == 'ins': return
                    if n.op in ('ld',) and n.uses == 1: return
                    nm(n); out(f'   {n.name} = {s.P_(n, True)}')
            def flush(e):  # what is needed by e, in order
                emit(e)
            # quadword loads used once inline unless stores come between: keep simple: name loads that are used in another block or after an effect
            E = s.eff[b]
            usepos = {}
            def mark(n, k, seen):
                if n.id in seen: return
                seen.add(n.id)
                if n.op == 'ld' and n.bl == b: usepos.setdefault(n.id, k)
                if n.op in ('w', 'hh', 'bb') and n.a[-1] is n.a[0]: pass
                for x in s.kids(n): mark(x, k, seen)
            for k, e in enumerate(E):
                for r in ([e[1], e[2]] if e[0] == 'st' else [e[1]] if e[0] in ('call', 'eff') else list(e[1].values()) if e[0] == 'mfc' else [e[2]] if e[0] == 'wrch' else []): mark(r, k, set())
            for k, e in enumerate(E):
                if e[0] == 'ld':
                    n = e[1]
                    if n.id not in s.used:
                        # its rotated forms may be used without it
                        continue
                    u = usepos.get(n.id)
                    between = u is None or any(x[0] in ('st', 'call', 'mfc') for x in E[k + 1:u])
                    if between and not n.printed:
                        w = [x for x in users.get(n.id, [])]
                        emit(n.a[0])
                        if len(w) == 1 and w[0].op in ('w', 'splat') and len(w[0].a) and w[0].uses >= 1 and not w[0].printed:
                            n.printed = True; n.name = None
                            if s.fixed.get(w[0].id): emit(w[0])
                            else:
                                emit(w[0])
                                if not w[0].name: nm(w[0]); out(f'   {w[0].name} = {s.P_(w[0], True)}')
                        elif not n.printed: n.printed = True; nm(n); out(f'   {n.name} = {s.P_(n, True)}')
                elif e[0] == 'st':
                    A, v = e[1], e[2]
                    if v.op == 'arg' and v.a[0][1:].isdigit() and (int(v.a[0][1:]) >= 80 or v.a[0] == 'r0') and base(A)[0].op == 'arg': continue
                    emit(A); q = v; pr = []; ka = split(A)
                    while q.op == 'ins' and not q.name:
                        k2 = split(q.a[2]); al = k2[0] == 'abs' or base(q.a[2])[0].op == 'arg' and (base(q.a[2])[0].a[0] == 'r1')
                        if k2[0] != ka[0] and not al: break
                        d = (k2[1] - ka[1]) % 16
                        if (ka[1] % 16) + d >= 16: d -= 16
                        if k2[0] == ka[0] and abs(k2[1] - ka[1]) < 16 and k2[1] != ka[1]: d = k2[1] - ka[1]
                        if k2[0] == ka[0] and k2[1] == ka[1]: d = 0
                        pr.append(N('ins', q.a[0], q.a[1], addi(A, d), q.a[3])); q = q.a[1]
                    isold = q.op == 'ld' and split(q.a[0])[0] == ka[0]
                    if pr and (isold or q.op in ('ins', 'phi') or True):
                        for z in pr: emit(z.a[0]); emit(z.a[2])
                        if not isold: emit(q)
                        for z in reversed(pr): out(f'   {"b" if z.a[3] == 1 else "h" if z.a[3] == 2 else "w" if z.a[3] == 4 else "d"}[{s.A(z.a[2])}] := {s.P_(z.a[0])}' + ('' if isold or z is not pr[-1] else f'      (rest: {s.P_(q)[:60]})'))
                    else: emit(v); out(f'   q[{s.A(A)}] := {s.P_(v)}')
                elif e[0] == 'call':
                    n = e[1]; emit(n); r = [u for u in users.get(n.id, []) if u.id in s.used]
                    t = s.P_(n, True)
                    if r: nm(n, 'c'); out(f'   {n.name} = {t}')
                    else: out(f'   {t}')
                elif e[0] == 'eff': nm(e[1], 'e'); out(f'   {e[1].name} = {s.P_(e[1], True)}')
                elif e[0] == 'wrch': emit(e[2]); out(f'   ch{e[1]} := {s.P_(e[2])}')
                elif e[0] == 'mfc':
                    for x in e[1].values(): emit(x)
                    m = e[1]; q = lambda k: s.P_(m[k]) if k in m else '-'
                    out(f'   MFC cmd={q(21)} ls={q(16)} ea={q(18)} size={q(19)} tag={q(20)}  @{e[2]:05X}')
                elif e[0] == 'text': out('   ' + e[1])
            # values that successors need
            t = s.term[b]
            for x in t[1:]:
                if isinstance(x, N): emit(x)
                elif isinstance(x, list):
                    for y in x: emit(y)
            for x in P.succ(f, s.B, b):
                for p in s.phis[x]:
                    if p.name:
                        for q, o in zip(s.pred[x], p.a[2]):
                            if q == b: emit(o)
            # defined here, used elsewhere
            if t[0] == 'if': out(f'   if ({"!" if t[1] else ""}{s.P_(t[3])}{t[2]}) goto {t[4]:05X}')
            elif t[0] == 'ifret': out(f'   if ({"!" if t[1] else ""}{s.P_(t[3])}{t[2]}) return{" to " + s.P_(t[4]) if s.P_(t[4]) != "r0" else ""} {", ".join(s.P_(x) for x in t[5])}')
            elif t[0] == 'goto': out(f'   goto {t[1]:05X}')
            elif t[0] == 'tail': out(f'   tail F_{t[1]:05X}({", ".join(s.P_(x) for x in t[2])})')
            elif t[0] == 'ret': out(f'   return {", ".join(s.P_(x) for x in t[1])}')
            elif t[0] == 'jump': out(f'   jump *{s.P_(t[1])}')
def _sx16(v): return v - 65536 if v >> 15 & 1 else v
if __name__ == '__main__':
    P = Prog(sys.argv[1], sys.argv[2], sys.argv[3])
    for a in sys.argv[4:]:
        f = int(a, 16); f = max(x for x in P.fn if x <= f); Fn(P, f).run()
