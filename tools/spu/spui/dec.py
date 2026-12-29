# mini decompiler: python dec.py DUMP CNT START END ; only executed blocks
import sys, struct; sys.path.insert(0, r'<workspace>/spu-work/sound/tools/spurecomp'); sys.dont_write_bytecode = True
from spu_isa import *
from dis import load
def fl(w):
    f = struct.unpack('>f', struct.pack('>I', w & 0xffffffff))[0]; return f
def const(w):
    w &= 0xffffffff; s = w - (1 << 32) if w >> 31 else w
    if -4096 < s < 0x40000: return str(s) if abs(s) < 10 else (hex(s))
    f = fl(w); return f"{f:.8g}f" if 1e-12 < abs(f) < 1e12 else f"0x{w:08X}"
class E:
    __slots__ = 'op a uses name mem k words'.split()
    def __init__(s, op, *a): s.op, s.a, s.uses, s.name, s.mem, s.k, s.words = op, a, 0, None, None, None, None
def C(words):
    e = E('const'); e.words = tuple(w & 0xffffffff for w in words); return e
def cs(e): return e.words
def splat(v): return C([v] * 4)
BIN = {'fa': '+', 'fs': '-', 'fm': '*', 'a': '+i', 'and': '&', 'or': '|', 'xor': '^', 'andc': '&~', 'ceq': '==i', 'cgt': '>i', 'clgt': '>u', 'fcgt': '>f', 'fceq': '==f', 'fcmgt': '|>|f', 'mpy': '*i', 'mpyu': '*u', 'orc': '|~', 'nor': '~|', 'shl': '<<', 'dfa': '+d', 'dfm': '*d', 'dfs': '-d'}
def base(e): # (expr, off) for a word sum
    if e.op == 'ai' : b, o = base(e.a[0]); return b, o + e.a[1]
    return e, 0
def sameaddr(x, y):
    bx, ox = base(x); by, oy = base(y)
    if bx.op == 'add' and by.op == 'add': return ox - oy == 0 and set(map(id, bx.a)) == set(map(id, by.a)) or None
    return bx is by and (ox - oy) == 0
def fmt(e, top=False):
    if e.name and not top: return e.name
    o, a = e.op, e.a; f = fmt
    if o == 'reg': return a[0]
    if o == 'const':
        w = e.words
        return const(w[0]) if len(set(w)) == 1 else ('(' + ', '.join(const(x) for x in w) + ')')
    if o == 'addr': return ' + '.join([f(x) for x in a[0]] + ([hex(a[1])] if a[1] else []))
    if o == 'load': return f"[{addr(a[0])}]"
    if o == 'loadw': return f"w[{addr(a[0])}]"
    if o == 'ins': return f"ins({f(a[1])}, {f(a[0])} @{addr(a[2])}{'b' if a[3]==1 else 'h' if a[3]==2 else '' if a[3]==4 else 'd'})"
    if o == 'el': return f"{f(a[0])}.{'xyzw'[a[1]]}"
    if o in BIN: return f"({f(a[0])} {BIN[o]} {f(a[1])})"
    if o == 'ai': return f"({f(a[0])} + {hex(a[1])})" if a[1] >= 0 else f"({f(a[0])} - {hex(-a[1])})"
    if o == 'sf': return f"({f(a[1])} -i {f(a[0])})"
    if o == 'fma': return f"({f(a[0])}*{f(a[1])} + {f(a[2])})"
    if o == 'fms': return f"({f(a[0])}*{f(a[1])} - {f(a[2])})"
    if o == 'fnms': return f"({f(a[2])} - {f(a[0])}*{f(a[1])})"
    if o == 'selb': return f"sel({f(a[2])} ? {f(a[1])} : {f(a[0])})"
    if o == 'shufb': return f"shuf({f(a[0])}, {f(a[1])}, {shuf(a[2])})"
    return f"{o}({', '.join(f(x) if isinstance(x, E) else const(x) for x in a)})"
def shuf(m):
    if m.op != 'const': return fmt(m)
    b = [w >> s & 255 for w in m.words for s in (24, 16, 8, 0)]; r = []
    for i in range(0, 16, 4):
        q = b[i:i + 4]
        if q[0] < 32 and q[0] % 4 == 0 and q == [q[0] + k for k in range(4)]: r.append(('xyzw' if q[0] < 16 else 'XYZW')[q[0] % 16 // 4])
        elif all(x == 0x80 for x in q): r.append('0')
        else: r.append(''.join('%02X' % x for x in q))
    return ''.join(r) if all(len(x) == 1 for x in r) else ' '.join(r)
def addr(e):
    b, o = base(e); s = fmt(b) if b.op != 'add' else fmt(b.a[0]) + ' + ' + fmt(b.a[1]); return s + (f" + {hex(o)}" if o > 0 else f" - {hex(-o)}" if o < 0 else '')
def run(ls, c, start, end):
    insn = {pc: decode(struct.unpack_from('>I', ls, pc)[0], pc) for pc in range(start, end, 4) if pc in c}
    tg = set()
    for pc, i in insn.items():
        t = target(i) if i else None
        if t is not None and i.name not in ('brsl', 'brasl'): tg.add(t)
        if i and i.name == 'ila' and start <= i.imm < end: tg.add(i.imm)
    pcs = sorted(insn); blocks = []; cur = []
    for pc in pcs:
        if cur and (pc != cur[-1] + 4 or pc in tg or c[pc][0] != c[cur[-1]][0]): blocks.append(cur); cur = []
        cur.append(pc); n = insn[pc].name
        if n[:2] in ('br', 'bi') : blocks.append(cur); cur = []
    if cur: blocks.append(cur)
    LI = liveness(ls, c, insn, blocks)
    last = None
    for b in blocks:
        gap = last is not None and b[0] != last + 4; last = b[-1]
        if gap: print('   ...')
        print(f"--- {b[0]:05X} x{c[b[0]][0]} ({c[b[0]][1]} jobs, {len(b)} insns)"); block(ls, insn, b, LI[b[0]])
def liveness(ls, c, insn, blocks):
    start = {b[0]: b for b in blocks}; IN = {b[0]: set() for b in blocks}; OUT = {b[0]: set() for b in blocks}
    RET = {0, 1, 2, 3} | set(range(80, 128)); ARG = {0, 1, 2} | set(range(3, 16)) | set(range(80, 128)); CLOB = set(range(4, 80))
    ch = True
    while ch:
        ch = False
        for b in reversed(blocks):
            i = insn[b[-1]]; n = i.name; nx = b[-1] + 4; o = set()
            if n in ('br', 'bra'): t = target(i); o |= IN.get(t, RET | ARG)
            elif n in COND_BR: o |= IN.get(target(i), set()) | IN.get(nx, set())
            elif n in ('brsl', 'brasl', 'bisl'): o |= ARG | (IN.get(nx, set()) - CLOB - {3})
            elif n == 'bi': o |= RET if i.ra == 0 else ALLR
            elif n in IND_COND: o |= ALLR
            else: o |= IN.get(nx, set())
            l = set(o)
            for pc in reversed(b):
                j = insn[pc]; l -= set(defs(j)); l |= set(uses(j))
            if o != OUT[b[0]] or l != IN[b[0]]: OUT[b[0]] = o; IN[b[0]] = l; ch = True
    return OUT
ALLR = set(range(128))
def block(ls, insn, b, LIVE):
    R = {}; out = []; stores = 0; alln = []
    def reg(r):
        if r not in R: R[r] = E('reg', f'r{r}')
        return R[r]
    def mk(op, *a):
        e = E(op, *a); alln.append(e); return e
    stmts = []  # (kind, ...)
    order = {}
    for pc in b:
        i = insn[pc]; n = i.name
        if n in NO_EFFECT and n not in ('stop', 'stopd'): continue
        ra = lambda: reg(i.ra)
        rb = lambda: reg(i.rb)
        if n == 'il': v = splat(sx(i.imm))
        elif n == 'ila': v = splat(i.imm)
        elif n == 'ilhu': v = splat(i.imm << 16)
        elif n == 'ilh': v = splat(i.imm << 16 | i.imm)
        elif n == 'iohl':
            o = reg(i.rt); v = C([w | i.imm for w in o.words]) if o.op == 'const' else mk('iohl', o, i.imm)
        elif n == 'fsmbi':
            by = [255 * (i.imm >> 15 - k & 1) for k in range(16)]; v = C([int.from_bytes(bytes(by[k:k + 4]), 'big') for k in range(0, 16, 4)])
        elif n == 'ai':
            x = ra(); v = C([w + i.imm for w in x.words]) if x.op == 'const' else (x if i.imm == 0 else mk('ai', x, i.imm))
            if i.imm and v.op == 'ai' and x.op == 'ai': v = mk('ai', x.a[0], x.a[1] + i.imm)
        elif n in ('ori', 'shlqbyi', 'rotqbyi') and i.imm == 0: v = ra()
        elif n == 'a': 
            x, y = ra(), rb(); v = mk('add', x, y)
        elif n in ('lqd', 'lqx', 'lqa', 'lqr'):
            if n == 'lqd': A = ra() if i.imm == 0 else mk('ai', ra(), i.imm * 16)
            elif n == 'lqx': 
                x, y = ra(), rb()
                if y.op == 'const': A = mk('ai', x, sgn(y.words[0]))
                elif x.op == 'const': A = mk('ai', y, sgn(x.words[0]))
                else: A = mk('add', x, y)
            else:
                ea = absaddr(i) if n == 'lqa' else pcrel(i); A = splat(ea)
                if ea >= 0xF000 and False: pass
            v = mk('load', A); v.mem = stores
            if A.op == 'const' and ('load', A.words[0]): v.k = ('lsconst', A.words[0])
        elif n in ('stqd', 'stqx', 'stqa', 'stqr'):
            if n == 'stqd': A = ra() if i.imm == 0 else mk('ai', ra(), i.imm * 16)
            elif n == 'stqx':
                x, y = ra(), rb()
                if y.op == 'const': A = mk('ai', x, sgn(y.words[0]))
                elif x.op == 'const': A = mk('ai', y, sgn(x.words[0]))
                else: A = mk('add', x, y)
            else: A = splat(absaddr(i) if n == 'stqa' else pcrel(i))
            stmts.append(('st', A, reg(i.rt), stores)); stores += 1; continue
        elif n in ('cwd', 'chd', 'cbd', 'cdd'): v = mk('mask', ra() if i.imm == 0 else mk('ai', ra(), i.imm if i.imm < 64 else i.imm - 128), {'b': 1, 'h': 2, 'w': 4, 'd': 8}[n[1]])
        elif n in ('cwx', 'chx', 'cbx', 'cdx'):
            x, y = ra(), rb(); A = mk('ai', x, sgn(y.words[0])) if y.op == 'const' else mk('ai', y, sgn(x.words[0])) if x.op == 'const' else mk('add', x, y); v = mk('mask', A, {'b': 1, 'h': 2, 'w': 4, 'd': 8}[n[1]])
        elif n == 'shufb':
            m = reg(i.rc)
            if m.op == 'mask': v = mk('ins', ra(), rb(), m.a[0], m.a[1])
            elif m.op == 'const' and len({m.words[k] for k in range(4)}) == 1 and m.words[0] in (0x00010203, 0x04050607, 0x08090a0b, 0x0c0d0e0f): v = mk('splat', el(mk, ra(), m.words[0] >> 26 & 3))
            else: v = mk('shufb', ra(), rb(), m)
        elif n in ('rotqbyi', 'shlqbyi') and i.imm in (4, 8, 12): v = mk('el', ra(), i.imm // 4) if n == 'rotqbyi' else el(mk, ra(), i.imm // 4, '~')
        elif n == 'rotqby':
            x, y = ra(), rb()
            if x.op == 'load' and same(x.a[0], y): v = mk('loadw', y); v.mem = x.mem
            else: v = mk('rotqby', x, y)
        elif n == 'mpya': v = mk('mpya', ra(), rb(), reg(i.rc))
        elif n in ('fma', 'fms', 'fnms', 'selb'): v = mk(n, ra(), rb(), reg(i.rc))
        elif n == 'fi' : v = mk('fi', ra(), rb())
        elif i.form == 'rr' and n not in ('rdch', 'rchcnt', 'wrch') and n[:2] != 'bi' and n not in ('fscrrd', 'fscrwr'):
            v = mk(n, ra()) if n in RA_ONLY else mk(n, ra(), rb())
        elif i.form in ('ri7', 'ri10', 'ri8') : 
            x = ra(); v = None
            if x.op == 'const' and n in ('shli', 'andi', 'ori'): v = C([{'shli': lambda w: w << i.imm, 'andi': lambda w: w & i.imm, 'ori': lambda w: w | i.imm}[n](w) for w in x.words])
            v = v or mk(n, x, i.imm)
        elif n == 'rdch': v = mk('rdch', i.ra); stmts.append(('eff', v)); 
        elif n == 'wrch': stmts.append(('wrch', i.ra, reg(i.rt))); continue
        elif n in ('br', 'bra'): stmts.append(('go', f"goto {target(i):05X}", [])); continue
        elif n in ('brsl', 'brasl'): stmts.append(('go', f"call {target(i):05X}", [])); R[i.rt] = splat(pc + 4); continue
        elif n in COND_BR: stmts.append(('go', f"if ({'!' if n in ('brz', 'brhz') else ''}%s) goto {target(i):05X}", [reg(i.rt)])); continue
        elif n in IND_COND: stmts.append(('go', f"if ({'!' if n in ('biz', 'bihz') else ''}%s) goto *%s", [reg(i.rt), ra()])); continue
        elif n == 'bi': stmts.append(('go', "return" if i.ra == 0 else "goto *%s", [] if i.ra == 0 else [ra()])); continue
        elif n == 'bisl': stmts.append(('go', "call *%s", [ra()])); R[i.rt] = splat(pc + 4); continue
        else: v = mk(n, *( [reg(i.rt)] if n in RT_READ else [])); stmts.append(('eff', v)) if n in ('fscrrd', 'fscrwr') else None
        if v is not None:
            R[i.rt] = v
            if v.op not in ('const', 'reg') : stmts.append(('def', i.rt, v))
    # final values: which regs live out? all last defs; print those not used in block or possibly used elsewhere
    final = {id(v): r for r, v in R.items() if v.op != 'reg'}
    # count uses
    cnt = {}
    def use(e):
        cnt[id(e)] = cnt.get(id(e), 0) + 1
        if cnt[id(e)] == 1:
            for x in e.a:
                if isinstance(x, E): use(x)
    def used(st):
        k = st[0]
        if k == 'st': return [st[1], st[2]]
        if k == 'wrch': return [st[2]]
        if k == 'go': return st[2]
        return []
    for st in stmts:
        for e in used(st): use(e)
    regs_final = {}
    for r, v in R.items():
        if v.op == 'reg' and v.a[0] == f'r{r}': continue
        if r in LIVE or v.op == 'const' and r in LIVE: regs_final[r] = v
    fin = {id(v) for v in regs_final.values()}
    printed = set(); tn = 0; seen = set()
    for st in stmts:
        k = st[0]
        if k == 'def':
            v = st[2]
            if id(v) in seen: continue
            seen.add(id(v))
            live = [r for r, x in regs_final.items() if x is v]
            u = cnt.get(id(v), 0)
            if v.op in ('mask',) and u: continue
            if not live and not u: continue
            if live or u > 1 or len(fmt(v, True)) > 110:
                if v.op in ('ai',) and not live and u: continue
                # name
                s = fmt(v, True); name = f"r{live[0]}'" if live else f"t{tn}"; 
                if not live: tn += 1
                v.name = name
                if len(live) == 1 and live[0] >= 80 and v.op == 'load' and base(v.a[0])[0].op == 'reg' and base(v.a[0])[0].a[0] == 'r1' and any(x[0] == 'go' and x[1] == 'return' for x in stmts): continue
                print(f"    {name} = {s}" + (('  // also ' + ', '.join(f'r{x}' for x in live[1:])) if len(live) > 1 else ''))
        elif k == 'st':
            s = fmt(st[2]); e = st[2]
            if e.op == 'reg' and e.a[0] in SAVES and base(st[1])[0].op == 'reg' and base(st[1])[0].a[0] == 'r1' and base(st[1])[1] < 0: continue
            if e.op == 'ins' and not e.name and same(e.a[2], st[1]): print(f"    w[{addr(e.a[2])}] := {fmt(e.a[0])}" + ('' if e.a[1].op == 'load' and same(e.a[1].a[0], st[1]) else f"   (rest of {fmt(e.a[1])})"))
            else: print(f"    [{addr(st[1])}] := {s}")
        elif k == 'wrch': print(f"    ch{st[1]} := {fmt(st[2])}")
        elif k == 'eff': st[1].name = f"e{tn}"; tn += 1; print(f"    {st[1].name} = {fmt(st[1], True)}")
        elif k == 'go': 
            out.append('    ' + (st[1] % tuple(fmt(x) for x in st[2]) if st[2] else st[1]))
    for r, v in regs_final.items():
        if v.op == 'const' and r: print(f"    r{r}' = {fmt(v)}")
        elif v.op == 'reg': print(f"    r{r}' = {v.a[0]}")
    for x in out: print(x)
def sx(v, b=16): return v - (1 << b) if v >> (b - 1) & 1 else v
def sgn(w): return w - (1 << 32) if w >> 31 else w
def el(mk, e, k, t=''): return mk('el', e, k) if k else e
def same(x, y):
    bx, ox = base(x); by, oy = base(y)
    if (ox - oy) % 16 and not (ox // 16 == oy // 16 and False):
        return False
    if bx is by: return ox // 16 == oy // 16 or ox == oy
    if bx.op == 'add' and by.op == 'add': return {id(bx.a[0]), id(bx.a[1])} == {id(by.a[0]), id(by.a[1])}
    return False
BIN['add'] = '+i'
SAVES = {f'r{k}' for k in range(80, 128)}
if __name__ == '__main__':
    ls, c = load(sys.argv[1], sys.argv[2]); run(ls, c, int(sys.argv[3], 16), int(sys.argv[4], 16))
