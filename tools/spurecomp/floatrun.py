"""Where a run of SPU float instructions has to look at its numbers (docs/SPU.md, "Float runs").

The host computes a run exactly as the SPU does as long as every number is finite and below 2^128. That does not need a look at every result: when the numbers that
go in are known to be below 2^K, the size of what comes out can be worked out here, and only where it could grow beyond the host's range another look is needed.
plan() finds a small set of values to check; everything else follows from them.

What is known about a register (a "fact"):
    ('c', words)   these four words, the preferred slot first
    ('b', e)       four finite numbers with a magnitude below 2^e
    ('m',)         every word is 0 or all ones
    None           nothing
"""
from spu_isa import *

FAST = {'fa', 'fs', 'fm', 'fma', 'fms', 'fnms'}
COMPARE = {'fcgt': 8, 'fcmgt': 2, 'fceq': 2, 'fcmeq': 2}               # host instructions saved when both numbers are known to be ordinary
MASKS = set('ceq cgt clgt ceqi cgti clgti fsm fcgt fcmgt fceq fcmeq'.split())
M32 = 0xffffffff
ZERO = -200
LEVELS = (62, 41, 31)                                                  # K: 2, 3 or 4 checked numbers can be multiplied before the next check
LIMIT = 128


def bound(f):
    """Magnitude below 2^this, or None."""
    if f is None: return None
    if f[0] == 'b': return f[1]
    if f[0] == 'm': return None
    e = [w >> 23 & 255 for w in f[1]]
    return None if 255 in e else max(x - 126 if x else ZERO for x in e)


def is_mask(f): return f is not None and (f[0] == 'm' or (f[0] == 'c' and all(w in (0, M32) for w in f[1])))


def selected(a, b, mask):
    """shufb with a known mask: (kind, sources). kind 'c': the words; 'max': every word is a whole word of these sources, or zero; None: bytes are mixed."""
    m = b''.join(w.to_bytes(4, 'big') for w in mask); words, src = [], set()
    ca = a[1] if a and a[0] == 'c' else None; cb = b[1] if b and b[0] == 'c' else None; known = True
    for k in range(0, 16, 4):
        s = m[k:k + 4]
        if all(x & 0xc0 == 0x80 for x in s): words.append(0); continue
        if any(x & 0x80 for x in s): return None, ()
        q = s[0] & 0x1f
        if q & 3 or any((x & 0x1f) != q + n for n, x in enumerate(s)): return None, ()
        src.add(q >> 4); c = cb if q >> 4 else ca
        if c is None: known = False
        else: words.append(c[(q & 15) >> 2])
    return ('c', tuple(words)) if known else ('max', tuple(sorted(src)))


def step(i, get, const):
    """What instruction i gives: ('fact', fact) | ('max', regs) | ('any', regs) | ('copy', reg). max: as large as the largest of them; any: not larger than any one."""
    n, a, b = i.name, i.ra, i.rb; UNKNOWN = ('fact', None)
    if n in ('il', 'ilh', 'ilhu', 'ila', 'fsmbi'):
        if n == 'il': w = (i.imm - 65536 if i.imm & 0x8000 else i.imm) & M32
        elif n == 'ilh': w = i.imm << 16 | i.imm
        elif n == 'ilhu': w = i.imm << 16
        elif n == 'ila': w = i.imm
        else: return 'fact', ('c', tuple(sum(255 << (24 - 8 * k) for k in range(4) if i.imm >> (15 - 4 * q - k) & 1) for q in range(4)))
        return 'fact', ('c', (w & M32,) * 4)
    if n == 'iohl':
        f = get(i.rt); return 'fact', ('c', tuple(w | i.imm for w in f[1])) if f and f[0] == 'c' else None
    if n[0:2] == 'lq':
        k = const(i.pc); return 'fact', ('c', tuple(w & M32 for w in k)) if k else None
    if n == 'ori' and not i.imm: return 'copy', a
    if n in ('rotqbyi', 'shlqbyi', 'rotqmbyi'):
        s = i.imm & 31 if n != 'rotqmbyi' else -i.imm & 31
        if n == 'rotqbyi': s &= 15
        if not s: return 'copy', a
        if s & 3: return UNKNOWN
        f = get(a); q = s >> 2
        if f and f[0] == 'c':
            w = f[1]; z = (0,) * 4
            return 'fact', ('c', w[q:] + w[:q] if n == 'rotqbyi' else (w + z + z)[q:q + 4] if n == 'shlqbyi' else ((z + z + w)[8 - q:12 - q]))
        if f and f[0] == 'm': return 'fact', f
        return 'max', (a,)
    if n == 'shufb':
        m = get(i.rc)
        if not m or m[0] != 'c': return UNKNOWN
        fa, fb = get(a), get(b); how, what = selected(fa, fb, m[1])
        if how == 'c': return 'fact', ('c', what)
        if how != 'max': return UNKNOWN
        src = tuple((a, b)[k] for k in what)
        return ('fact', ('m',)) if all(is_mask(get(r)) for r in src) else ('max', src)
    if n == 'selb':
        if not is_mask(get(i.rc)): return UNKNOWN
        return ('fact', ('m',)) if is_mask(get(a)) and is_mask(get(b)) else ('max', (a, b))
    if n in MASKS: return 'fact', ('m',)
    if n in ('and', 'or', 'xor', 'nor', 'nand', 'andc', 'orc', 'eqv'):
        fa, fb = get(a), get(b)
        if is_mask(fa) and is_mask(fb): return 'fact', ('m',)
        if n == 'and': return 'any', (a, b)                            # fewer bits of the magnitude: not larger
        if n == 'andc': return 'any', (a,)
        if n in ('or', 'xor'):
            for x, y in ((a, fb), (b, fa)):
                if y and y[0] == 'c' and not any(w & 0x7fffffff for w in y[1]): return 'max', (x,)     # only the sign
        return UNKNOWN
    if n in ('andi', 'andhi', 'andbi'): return 'any', (a,)
    if n in ('csflt', 'cuflt'): return 'fact', ('b', 32 - (155 - i.imm))
    return UNKNOWN


def advance(facts, i, const):
    """Facts after instruction i, for what is not float arithmetic of a run."""
    d = defs(i)
    if not d: return
    f = None
    if i.name not in FAST:
        how, x = step(i, facts.get, const)
        if how == 'fact': f = x
        elif how == 'copy': f = facts.get(x)
        else:
            e = [bound(facts.get(r)) for r in x]
            if how == 'any': e = [q for q in e if q is not None]
            if e and None not in e: f = ('b', max(e) if how == 'max' else min(e))
    for r in d:
        if f is None or len(d) > 1: facts.pop(r, None)
        else: facts[r] = f


class Plan:
    """run: the instructions; names(k, r): the value instruction k reads in register r. Result: checks (values), K, fast (positions of comparisons that can be the host's)."""
    def __init__(p, run, facts, const):
        reg = {}; vals = []; p.ops = ops = []; p.name = name = []           # value numbers; name: ('r', register) for what comes in, ('t', position) for results
        fact = []
        def new(n, f): name.append(n); fact.append(f); return len(name) - 1
        def val(r):
            if r not in reg: reg[r] = new(('r', r), facts.get(r))
            return reg[r]
        get = lambda r: fact[val(r)]
        p.known = {}
        for k, i in enumerate(run):
            d = defs(i)
            if i.name in FAST:
                a, b = val(i.ra), val(i.rb); c = val(i.rc) if i.name in ('fma', 'fms', 'fnms') else None
                v = new(('t', k), None); ops.append(('mul' if i.name == 'fm' else 'add' if c is None else 'mad', v, a, b, c)); reg[d[0]] = v; continue
            if not d: continue
            if i.name in COMPARE: a, b = val(i.ra), val(i.rb); ops.append(('cmp', None, a, b, (k, COMPARE[i.name])))
            how, x = step(i, get, const)
            if len(d) > 1: how, x = 'fact', None
            if how == 'copy': reg[d[0]] = val(x); continue
            if how == 'fact':
                for r in d: reg[r] = new(('t', k), x)
                continue
            src = tuple(val(r) for r in x); v = new(('t', k), None); ops.append((how, v, src, None, None)); reg[d[0]] = v
        p.base = [bound(f) for f in fact]
        p.solve()

    def eval(p, checks, K):
        """Cost of checking exactly these values, or None if that leaves something that could leave the host's range unseen."""
        b = list(p.base); cost = len(checks)
        for v in checks:
            if b[v] is None or b[v] > K: b[v] = K
        for how, v, x, y, z in p.ops:
            if how == 'cmp':
                if b[x] is None or b[y] is None: cost += z[1]
                continue
            if how == 'max': e = [b[q] for q in x]; e = None if None in e else max(e)
            elif how == 'any': e = [b[q] for q in x if b[q] is not None]; e = min(e) if e else None
            else:
                bx, by = b[x], b[y]
                if bx is None or by is None or (how == 'mad' and b[z] is None): e = None
                elif how == 'mul': e = bx + by
                elif how == 'add': e = max(bx, by) + 1
                else: e = max(bx + by, b[z]) + 1
                if e is not None and e > LIMIT: e = None
                if e is None and v not in checks: return None
            b[v] = K if v in checks and (e is None or e > K) else e
        p.last = b
        return cost

    def solve(p):
        results = [o[1] for o in p.ops if o[0] in ('mul', 'add', 'mad')]; used = {}
        for how, v, x, y, z in p.ops:                                   # how often float arithmetic looks at a value, also through moves
            for q in (x if how in ('max', 'any') else (x, y) + ((z,) if how == 'mad' else ())): used[q] = used.get(q, 0) + 1
        others = [v for v in used if v not in set(results) and p.base[v] is None]
        # Candidates come out one after the other as long as what is left still covers everything. Two orders: results first, which leaves the numbers that come in; and the other way round.
        best = None
        for K in LEVELS:
            for order in (sorted(results, key=lambda v: used.get(v, 0)) + sorted(others, key=lambda v: used[v]), sorted(others, key=lambda v: used[v]) + sorted(results, key=lambda v: used.get(v, 0))):
                c = set(results) | set(others); cost = p.eval(c, K)
                for v in order:
                    c.discard(v); n = p.eval(c, K)
                    if n is None or n > cost: c.add(v)
                    else: cost = n
                if best is None or cost < best[0]: best = (cost, K, c)
            if best[0] <= 1: break
        p.cost, p.K, p.checks = best[0], best[1], {p.name[v] for v in best[2]}
        p.eval(best[2], p.K); b = p.last
        p.fast = {o[4][0] for o in p.ops if o[0] == 'cmp' and b[o[2]] is not None and b[o[3]] is not None}
