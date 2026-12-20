"""Finds code, control flow and function boundaries in one SPU program."""
from spu_isa import *

PAD = {'nop', 'lnop', 'hbr', 'hbra', 'hbrr'}
END = {'br', 'bra', 'bi', 'iret'}
HALTS = {'heq', 'heqi', 'hgt', 'hgti', 'hlgt', 'hlgti'}
CALLS = {'brsl', 'brasl', 'bisl', 'bisled'}

# Values tracked within a basic block: ('abs', v) or ('rel', v) = v + load bias. Preferred word only.
def step(state, i, p):
    n = i.name
    def g(r): return state.get(r)
    v = None
    if n in ('ila', 'il'):
        v = ('abs', i.imm if n == 'ila' else (i.imm - 65536 if i.imm & 0x8000 else i.imm) & 0xffffffff)
    elif n == 'ilhu': v = ('abs', i.imm << 16)
    elif n == 'ilh': v = ('abs', i.imm << 16 | i.imm)
    elif n == 'iohl' and g(i.rt) and g(i.rt)[0] == 'abs': v = ('abs', g(i.rt)[1] | i.imm)
    elif n in ('brsl', 'brasl') : v = ('rel' if p.pic else 'abs', i.pc + 4)
    elif n == 'ai' and g(i.ra): v = (g(i.ra)[0], g(i.ra)[1] + i.imm & 0xffffffff)
    elif n == 'andi' and g(i.ra) and g(i.ra)[0] == 'abs': v = ('abs', g(i.ra)[1] & i.imm & 0xffffffff)
    elif n in ('ori', 'shlqbyi', 'rotqbyi') and i.imm == 0: v = g(i.ra)
    elif n in ('a', 'sf') and g(i.ra) and g(i.rb):
        (ka, a), (kb, b) = g(i.ra), g(i.rb)
        if n == 'a' and 'abs' in (ka, kb): v = ('rel' if 'rel' in (ka, kb) else 'abs', a + b & 0xffffffff)
        if n == 'sf':                        # rb - ra
            if ka == 'abs': v = (kb, b - a & 0xffffffff)
            elif kb == 'rel': v = ('abs', b - a & 0xffffffff)
    for r in defs(i):
        if v is None: state.pop(r, None)
        else: state[r] = v
    if not defs(i): return
    r = defs(i)[0]
    if v is None and r in state: del state[r]

class Analysis:
    def __init__(s, p):
        s.p = p
        s.insn = {}            # addr -> Insn (reached)
        s.leaders = set()
        s.call_targets = set() # direct call targets
        s.roots = set()        # other externally enterable function starts
        s.taken = set()        # address constants that point into code
        s.const_br = {}        # pc of bi -> resolved constant address
        s.const_kind = {}
        s.jumps = {}           # pc of bi -> (list of link addresses)
        s.table_words = set()
        s.unresolved = []      # plain indirect jumps through something other than $0
        s.bad = {}             # address -> reason
        s.mfc = {}             # observed constants written to channel 21
        s.channels = {}
        s.facts = {}           # pc -> constant effective address of a load/store
        s.seen_const = set()
        s.run()

    def fetch(s, a):
        if a in s.insn: return s.insn[a]
        if not s.p.in_text(a) or a & 3 or a in s.table_words: return None
        i = decode(s.p.word(a), a)
        if i: s.insn[a] = i
        return i

    def plausible(s, a):
        """Is there a decodable run of code from a to an unconditional transfer?"""
        n = 0
        while n < 4000:
            if a in s.insn: return n > 0
            if not s.p.in_text(a) or a in s.table_words: return False
            i = decode(s.p.word(a), a)
            if not i or i.name in ('stop', 'mfspr', 'mtspr', 'iret', 'bisled'): return False
            t = target(i)
            # A relative call may leave the program: jobs call resident code after their image (wws31: brsl to 0x49a8), and translated
            # functions do so everywhere. Rejecting it left out functions reached only through an address constant whenever they made
            # such a call (wws31 0x36e8, called through ila $3 at 0xa0: "branch to an address that was not recompiled" in Corinth Sands).
            if t is not None and (i.name in ('bra', 'brasl') or (not s.p.in_text(t) and i.name != 'brsl')): return False
            if i.name in ('br', 'bra'): return True
            if i.name == 'bi': return i.word & 0x13c07f == 0    # reserved fields clear; D and E allowed
            a += 4; n += 1
        return False

    def find_table(s, pc):
        """GCC places the jump table right after the bi. The bound is the clgti before it."""
        bound = None
        for a in range(pc - 4, pc - 4 * 60, -4):
            i = s.insn.get(a) or (decode(s.p.word(a), a) if s.p.in_text(a) else None)
            if not i: break
            if i.name == 'clgti' and i.imm > 0: bound = i.imm + 1; break
            if i.name in END: break
        t = pc + 4
        ok = lambda x: x is not None and s.p.in_text(x) and not x & 3
        if bound:
            w = [s.p.word(t + 4 * k) for k in range(bound)]
            if None in w: return None
            rel = [(t + x) & 0xffffffff for x in w]
            # Position independent code stores offsets from the table, fixed code stores addresses.
            for out in ((rel, w) if s.p.pic else (w, rel)):
                if all(ok(x) for x in out): break
            else: bound = None
        if not bound:                       # entries run up to the first case body that follows the table
            for base in ((t, 0) if s.p.pic else (0, t)):
                out, end = [], s.p.text[-1][1]
                for a in range(t, end, 4):
                    if a >= end: break
                    x = s.p.word(a)
                    if x == 0 or not ok(x + base) or a in s.insn: break
                    out.append(x + base)
                    if x + base > t: end = min(end, x + base)
                if len(out) >= 2 and all(decode(s.p.word(x), x) for x in out): break
            else: return None
            bound = len(out)
        s.table_words |= {t + 4 * k for k in range(bound)}
        return out

    def trace(s, roots):
        work, p_pic = list(roots), s.p.pic
        while work:
            a = work.pop()
            if a in s.leaders: continue
            s.leaders.add(a)
            st = {}
            while True:
                fresh = a not in s.insn
                i = s.fetch(a)
                if not i:
                    s.bad[a] = 'undecodable' if s.p.in_text(a) else 'outside text'; break
                n, t = i.name, target(i)
                if n == 'ila' and s.p.in_text(i.imm) and not i.imm & 3: s.seen_const.add(i.imm)
                if n in ('rdch', 'wrch', 'rchcnt'):
                    s.channels[(n, i.ra)] = s.channels.get((n, i.ra), 0) + fresh
                    if n == 'wrch' and i.ra == 21:
                        v = st.get(i.rt)
                        k = v[1] & 0xff if v else None
                        if fresh: s.mfc[k] = s.mfc.get(k, 0) + 1
                ea = None
                if n in ('lqd', 'stqd') and st.get(i.ra): ea = (st[i.ra][0], st[i.ra][1] + i.imm * 16)
                elif n in ('lqr', 'stqr'): ea = ('rel' if s.p.pic else 'abs', pcrel(i))
                elif n in ('lqa', 'stqa'): ea = ('abs', absaddr(i))
                elif n in ('lqx', 'stqx') and st.get(i.ra) and st.get(i.rb):
                    (ka, x), (kb, y) = st[i.ra], st[i.rb]
                    if 'abs' in (ka, kb): ea = ('rel' if 'rel' in (ka, kb) else 'abs', x + y)
                if ea: s.facts[a] = (ea[0], ea[1] & 0x3fff0)
                elif a in s.facts: del s.facts[a]
                if n in ('brsl', 'brasl'):
                    if t == a + 4:                       # reads the program counter
                        step(st, i, s.p); a += 4
                        if a in s.leaders: break
                    else:
                        if s.p.in_text(t): s.call_targets.add(t); work.append(t)
                        work.append(a + 4); break
                    continue
                if n in CALLS: work.append(a + 4); break
                if n in ('br', 'bra'): work.append(t) if s.p.in_text(t) else None; break
                if t is not None or n in IND_COND:
                    if t is not None: work.append(t)
                    else:
                        v = st.get(i.ra)
                        s.const_br.pop(a, None)
                        if v and v[0] == ('rel' if p_pic else 'abs') and s.p.in_text(v[1]) and not v[1] & 3:
                            s.const_br[a], s.const_kind[a] = v[1], v[0]; work.append(v[1])
                    work.append(a + 4); break
                if n == 'bi':
                    v = st.get(i.ra)
                    s.const_br.pop(a, None)
                    if v and v[0] == ('rel' if p_pic else 'abs') and s.p.in_text(v[1]) and not v[1] & 3:
                        s.const_br[a], s.const_kind[a] = v[1], v[0]; work.append(v[1])
                    elif i.ra:
                        tb = s.find_table(a)
                        if tb: s.jumps[a] = tb; work += tb
                        elif a not in s.unresolved: s.unresolved.append(a)
                    break
                if n == 'iret': break
                if n in ('stop', 'stopd'): work.append(a + 4); break
                step(st, i, s.p)
                a += 4
                if a in s.leaders: break

    def run(s):
        p = s.p
        s.roots |= {p.entry, *p.roots}
        s.trace(s.roots)
        done = set()
        while True:
            # Address constants: keep those that are code.
            new = set()
            for c in sorted(s.seen_const - done):
                done.add(c)
                if c in s.insn: s.taken.add(c); new.add(c)
                elif s.plausible(c): s.taken.add(c); new.add(c)
            # Words in data that look like code pointers.
            for b, e in [(p.base, p.base + len(p.image))]:
                for a in range(b, e - 3, 4):
                    if a in s.insn or a in s.table_words: continue
                    w = p.word(a)
                    if w in done or w & 3 or not p.in_text(w): continue
                    # plain small integers are far more common than pointers in raw modules
                    if w in s.insn:
                        if w in s.leaders and w in s.call_targets or w in s.taken or w in s.roots: continue
                        if not s.starts_function(w): continue
                        done.add(w); s.taken.add(w); new.add(w)
                    elif s.plausible(w) and s.starts_function(w):
                        done.add(w); s.taken.add(w); new.add(w)
            if new:
                s.trace(new); continue
            # Gaps: code only reachable through pointers we cannot see.
            g = s.sweep()
            if not g: break
            s.roots |= g; s.trace(g)
        s.leaders = {a for a in s.leaders if a in s.insn}

    def starts_function(s, a):
        """The word before is the end of something: padding, an unconditional transfer or non-code."""
        a -= 4
        while s.p.in_text(a):
            i = s.insn.get(a) or decode(s.p.word(a), a)
            if not i or a in s.table_words: return True
            if i.name in PAD or i.word == 0: a -= 4; continue
            return i.name in END
        return True

    def sweep(s):
        p, out = s.p, set()
        for b, e in p.text:
            a = b
            while a < e:
                if a in s.insn or a in s.table_words: a += 4; continue
                i = decode(p.word(a), a)
                if not i or i.name in PAD or i.word == 0: a += 4; continue
                if s.plausible(a) and (p.kind == 'elf' or s.looks_like_entry(a)):
                    out.add(a); return out     # one at a time: tracing it usually explains what follows
                # skip to after this run of non-code
                a += 4
        return out

    def looks_like_entry(s, a):
        """Raw images mix tables into the text range. Code starts on an even word or right after other code or a
        jump table, and no word shortly before it is undecodable."""
        if s.run_len(a) < 3: return False
        b = a - 4
        while s.p.in_text(b) and b not in s.insn and b not in s.table_words and a - b <= 32:
            if not decode(s.p.word(b), b): return False
            b -= 4
        return not a & 4 or a - 4 in s.insn or a - 4 in s.table_words

    def run_len(s, a):
        n = 0
        while s.p.in_text(a) and a not in s.insn:
            i = decode(s.p.word(a), a)
            if not i: break
            n += 1
            if i.name in END: break
            a += 4
        return n
