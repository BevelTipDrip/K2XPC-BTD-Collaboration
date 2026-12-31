"""Which registers really have to pass through the context (c.r) around calls.

A translated function keeps registers in host variables. Without knowledge of the other functions all that have changed are stored before a call and all that
are needed are read back after it. This module looks at whole programs and finds, for every procedure that is called directly and returns normally:
  USE   registers it may read before it writes them (its own prologue reads the ones it saves),
  MOD   registers that may hold something else after it,
  KILL  registers it writes on every way to its return,
and for every block the registers whose values may still be read by anything (live). Jumps to computed addresses and functions that do not return normally count as
"all registers". Indirect calls, calls out of the program and callers outside of it are taken to follow the SPU's calling convention.

A function that stores $80..$127 in its frame only to load them back before it returns does not use them: what it stores may be anything, and the caller keeps them
in host variables across the call.

A call through a pointer goes to a procedure whose address the program knows ("outside"), or out of the program (the job manager, the task system call). So it reads what any of
the former may read plus the few argument registers that calls out of the program have, and what such a procedure leaves behind is read by nobody but the places
with such calls. Taking all of $2..$31 for arguments and results kept some 20 dead registers alive through most functions, stored and loaded at each call.

Normal return: "bi" to the value the link register ($0) had at entry. That, and that $1 and $80..$127 come back unchanged, is proven by following the values through registers and the
stack frame. Taken from the calling convention: stores through other pointers do not hit the places where a frame keeps saved registers; unknown callees preserve $1 and
$80..$127, get their arguments in $2..$31 and return values in $3..$31. A build with --poison puts garbage into every register that is taken for dead, and checks the
saved ones, while the game runs (docs/SPU.md).
"""
import collections
from spu_isa import *
from analyze import CALLS, HALTS

ALL = (1 << 128) - 1
SAVED = (ALL >> 80 << 80) | 2                                          # $1, $80..$127
# The programs this is done for: the ones the frame waits for, where it was measured to help and compared with recordings of the game (tests/tape). For the others all of $2..$31 count.
CLOSED = {'elf06', 'elf07', 'elf08', 'elf13', 'wws01'}
# Programs with jumps out of a table of functions (see RegFlow, "handed") for which the analysis is used all the same: they were compared with recordings of the game, also with --poison. elf00, elf02, elf05, elf12, elf19 and
# elf20 have such jumps too and are understood as well, but there is no recording of them yet: every register goes through the context there.
HANDED = {'elf01'}
ARGS = (1 << 32) - 1
OUT = (1 << 13) - 4                                                    # what code outside of the program may read as arguments: $2..$12
RESULT = (ARGS & ~4) | SAVED                                          # what a procedure called through a pointer may leave for its caller (calling convention)
CLOBBERED = ALL & ~SAVED
mask = lambda rs: sum(1 << r for r in set(rs))
s32 = lambda v: (v & 0xffffffff) - ((v & 0x80000000) << 1)

def follow(i, R, M):
    """One instruction on abstract values: ('e', r) what r held at entry, ('s', k) stack pointer at entry + k, ('c', v) the constant v in all words."""
    n, v = i.name, None
    def add(a, b):
        if a and b:
            if a[0] == 'c' and b[0] == 'c': return ('c', s32(a[1] + b[1]))
            if 'c' in (a[0], b[0]) and 's' in (a[0], b[0]): return ('s', s32(a[1] + b[1]))
    if n in ('stqd', 'stqx', 'lqd', 'lqx'):
        a = add(R.get(i.ra), ('c', i.imm * 16) if n[-1] == 'd' else R.get(i.rb))
        slot = a[1] & ~15 if a and a[0] == 's' else None
        if n[0] == 's':
            if slot is not None:
                if R.get(i.rt): M[slot] = R[i.rt]
                else: M.pop(slot, None)
            return
        if slot is not None: v = M.get(slot)
    elif n == 'il': v = ('c', s32(i.imm - 65536 if i.imm & 0x8000 else i.imm))
    elif n == 'ila': v = ('c', i.imm)
    elif n == 'ilhu': v = ('c', s32(i.imm << 16))
    elif n == 'iohl':
        a = R.get(i.rt)
        if a and a[0] == 'c': v = ('c', s32(a[1] | i.imm))
    elif n == 'ai': v = add(R.get(i.ra), ('c', i.imm))
    elif n == 'a': v = add(R.get(i.ra), R.get(i.rb))
    elif n == 'sf':                                                    # rb - ra
        a = R.get(i.ra)
        if a and a[0] == 'c': v = add(R.get(i.rb), ('c', -a[1]))
    elif n in ('ori', 'shlqbyi', 'rotqbyi') and i.imm == 0: v = R.get(i.ra)
    for r in defs(i):
        if v: R[r] = v
        else: R.pop(r, None)

class RegFlow:
    def __init__(f, g, external_all):
        f.g = g; B = f.B = g.blocks; an = g.an; f.compiled = g.p.kind == 'elf'
        f.use, f.df, f.callee = {}, {}, {}; f.closed = g.p.name in CLOSED; f.out = OUT if f.closed else ARGS
        for b in B:
            u = d = 0
            for i in g.insns(b):
                u |= mask(uses(i)) & ~d; d |= mask(defs(i))
            f.use[b], f.df[b] = u, d
            ins, kind, s, cont = B[b]
            if kind == 'call':
                i = ins[-1]; t = target(i) if i.name in ('brsl', 'brasl') else None
                f.callee[b] = t if t in B and i.pc not in g.special_calls else None
        outside = {a for a in an.roots | an.taken | set(g.extra) if a in B}
        for b, (ins, kind, s, cont) in B.items():                      # a call's target that is also reached by a jump stays a procedure; its address may be known elsewhere
            if kind in ('cbi', 'icond') and ins[-1].word & 0xc0000: outside.update(x for x in s if x in B)
        if external_all: outside |= {t for t in f.callee.values() if t is not None}
        f.outside = outside; f.link = {}                               # procedure -> register with the return address ($0 but for hand-written code); -1: not always the same
        for b, t in f.callee.items():
            if t is not None: l = B[b][0][-1].rt; f.link[t] = l if f.link.get(t, l) == l else -1
        called = {t for t in f.callee.values() if t is not None}; f.keeps, f.normal, f.restored = {}, {}, {} # (f.normal empty: f.walk trusts every callee)
        # Constants that happen to be addresses of code (register numbers, sizes) were taken for pointers. Where code entered there would return with the stack pointer
        # somewhere else than at its entry, it is the middle of a function. Only for programs in which every computed jump is understood.
        f.refused = set()
        # A call right before the first instruction of another function does not return (exit, assertions): that function is not part of this one.
        f.noreturn = {b for b, (ins, kind, s, cont) in B.items() if kind in ('call', 'stop') and cont in called}
        # A jump to an address out of a table of functions (a virtual function called as the last thing) goes to the start of a procedure and not into the middle of one, if the frame is gone and the link register holds the
        # return address again: code in the middle of a function has a frame. Then such a jump does not keep the others from being told apart either.
        f.procs = sorted(called | outside); odd = set(an.unresolved)
        if odd and not external_all:
            handed = collections.defaultdict(list)
            for p in f.procs:
                f.walk(p)
                for b, R in f.exits.items():
                    if (pc := B[b][0][-1].pc) in odd: handed[pc].append(R.get(1) == ('s', 0) and R.get(0) == ('e', 0))
            odd = {a for a in odd if not any(handed[a])}                # (entered in the middle of its function, the same code ends with another stack pointer)
        f.odd = odd                                                    # jumps that nothing is known about: then nothing here can be relied on
        if not odd and not external_all:
            for a in sorted((an.taken & outside) - set(an.roots) - set(g.extra)):
                f.walk(a); off = {sp for sp in f.sp_at_exit if sp is not None}
                if off and 0 not in off: f.refused.add(a); outside.discard(a)
        f.procs = sorted(called | outside)
        f.body = {p: f.reach(p) for p in f.procs}
        f.inside = collections.defaultdict(list)                       # block -> procedures it is part of
        for p in f.procs:
            for b in f.body[p]: f.inside[b].append(p)
        f.prove(); f.summaries(); f.liveness()

    def reach(f, p):
        seen, work = set(), [p]
        while work:
            b = work.pop()
            if b in seen or b not in f.B: continue
            seen.add(b); _, _, s, cont = f.B[b]; work += s
            if cont is not None and b not in f.noreturn: work.append(cont)
        return seen

    # ---- normal returns and registers that come back
    def prove(f):
        f.keeps = {p: SAVED for p in f.procs}                          # assumed, then corrected until nothing changes
        f.normal = {p: True for p in f.procs}
        f.restored = {}                                                # (procedure, returning block) -> registers that hold what they held at entry
        todo = set(f.procs); callers = collections.defaultdict(set)
        for b, t in f.callee.items():
            if t is not None: callers[t].update(f.inside[b])
        while todo:
            p = todo.pop(); ok, keeps = f.walk(p)
            if ok != f.normal[p] or keeps != f.keeps[p]: f.normal[p], f.keeps[p] = ok, keeps; todo |= callers[p]
        # Stores that only save a register for its caller: in every procedure they are part of, the register still holds its value from the entry, comes back, and is not
        # loaded into another one.
        f.saves = {}; leaks = collections.defaultdict(int); seen = []
        for p in f.procs:
            def note(i, b, R, M):
                if i.name in ('stqd', 'stqx') and i.rt >= 80: seen.append((p, i.pc, i.rt, R.get(i.rt) == ('e', i.rt)))
                elif i.name in ('lqd', 'lqx'):
                    R2 = dict(R); follow(i, R2, M); v = R2.get(i.rt)
                    if v and v[0] == 'e' and v[1] != i.rt: leaks[p] |= 1 << v[1]
            f.walk(p, note)
        last = {}                                                      # a block may be walked several times: the last state is the final one
        for p, pc, rt, same in seen: last[p, pc] = (rt, same)
        for (p, pc), (rt, same) in last.items():
            f.saves[pc] = f.saves.get(pc, True) and same and f.normal[p] and bool(f.keeps[p] >> rt & 1) and not leaks[p] >> rt & 1
        f.saved = {}                                                   # block -> registers it only saves
        for b in f.B:
            u = d = v = 0
            for i in f.g.insns(b):
                only = 1 << i.rt if f.saves.get(i.pc) else 0
                u |= mask(uses(i)) & ~d & ~only; v |= only & ~d; d |= mask(defs(i))
            f.use[b], f.saved[b] = u, v & ~u

    def walk(f, p, note=None):
        B = f.B; start = {r: ('e', r) for r in range(128)}; start[1] = ('s', 0)
        IN = {p: (start, {})}; work = [p]; ok = True; EXIT = {}
        while work:
            b = work.pop(); R, M = dict(IN[b][0]), dict(IN[b][1]); ins, kind, s, cont = B[b]
            for i in f.g.insns(b):
                if note: note(i, b, R, M)
                follow(i, R, M)
            succ = list(s)
            if kind in ('bi', 'icond'):
                i = ins[-1]
                if kind == 'bi' or len(s) < 2: EXIT[b] = (i.name != 'iret' and R.get(i.ra) == ('e', f.link.get(p, 0)), R)
            elif kind == 'bad': EXIT[b] = (False, R)
            if kind in ('call', 'stop') and b not in f.noreturn:
                succ.append(cont); t = f.callee.get(b)
                keep = f.keeps[t] if t is not None and f.normal.get(t) else SAVED if t is None or f.compiled or not f.normal else 0
                R = {r: v for r, v in R.items() if keep >> r & 1}; sp = R.get(1)
                if sp and sp[0] == 's': M.pop((sp[1] & ~15) + 16, None) # where a callee keeps $0
                else: M = {}
            for x in succ:
                if x not in B: ok = False; continue
                if x not in IN: IN[x] = (dict(R), dict(M)); work.append(x); continue
                r0, m0 = IN[x]; n = len(r0) + len(m0)
                for k in [k for k, v in r0.items() if R.get(k) != v]: del r0[k]
                for k in [k for k, v in m0.items() if M.get(k) != v]: del m0[k]
                if len(r0) + len(m0) != n: work.append(x)
        f.exits = {b: R for b, (_, R) in EXIT.items()}
        keeps = SAVED; f.sp_at_exit = [v[1] if (v := R.get(1)) and v[0] == 's' else None for _, R in EXIT.values()]
        for b, (good, R) in EXIT.items():
            same = mask(r for r in range(128) if R.get(r) == (('s', 0) if r == 1 else ('e', r)))
            ok &= good; keeps &= same; f.restored[p, b] = same
        return ok, keeps if ok else 0

    # ---- what a call to a procedure reads, changes and certainly overwrites
    def known(f, b):
        """The procedure a block calls, or None if nothing is known about it."""
        t = f.callee.get(b); return t if t is not None and f.normal[t] else None
    def returns(f, b):
        """Does the block end in a return? (For procedures that return normally.)"""
        k, s = f.B[b][1], f.B[b][2]; return k == 'bi' or (k == 'icond' and len(s) < 2)

    def summaries(f):
        B = f.B; f.MOD = {p: 0 for p in f.procs}; f.USE = {p: 0 for p in f.procs}; f.KILL = {p: ALL for p in f.procs}
        normal = [p for p in f.procs if f.normal[p]]
        for p in f.procs:
            if not f.normal[p]: f.MOD[p] = f.USE[p] = ALL; f.KILL[p] = 0
        own = {p: 0 for p in normal}
        for p in normal:
            for b in f.body[p]:
                own[p] |= f.df[b]
                if B[b][1] == 'stop' or (b in f.callee and f.callee[b] is None): own[p] |= CLOBBERED
                elif b in f.callee and f.known(b) is None: own[p] = ALL
        again = True
        while again:
            again = False
            for p in normal:
                m = own[p]
                for b in f.body[p]:
                    t = f.known(b) if b in f.callee else None
                    if t is not None: m |= f.MOD[t]
                m &= ~f.keeps[p]                                       # (a callee that is not understood keeps what f.walk assumed)
                if m != f.MOD[p]: f.MOD[p] = m; again = True
        again = True
        while again:                                                   # certainly overwritten: forwards, what all ways have in common
            again = False
            for p in normal:
                IN = {p: 0}; work = [p]; kill = ALL
                while work:
                    b = work.pop(); o = IN[b] | f.df[b]; _, kind, s, cont = B[b]
                    if f.returns(b): kill &= o
                    if b in f.callee:
                        t = f.known(b)
                        if t is not None: o |= f.KILL[t]
                    for x in list(s) + ([cont] if cont is not None and b not in f.noreturn else []):
                        if x not in f.body[p]: continue
                        n = IN.get(x, ALL) & o
                        if x not in IN or n != IN[x]: IN[x] = n; work.append(x)
                kill &= ~f.keeps[p]
                if kill != f.KILL[p]: f.KILL[p] = kill; again = True
        again = True; f.pointed = f.out                                # what a call through a pointer may read
        while again:
            again = False
            for p in normal:
                u = f.backwards(f.body[p], lambda b: 0)[p]
                if u != f.USE[p]: f.USE[p] = u; again = True
            for p in f.outside & set(normal) if f.closed else ():
                if f.USE[p] & ~f.pointed: f.pointed |= f.USE[p]; again = True

    def backwards(f, blocks, at_return, passed=lambda b: 0):
        B = f.B; live = {b: 0 for b in blocks}; pred = collections.defaultdict(list)
        for b in blocks:
            for x in list(B[b][2]) + ([B[b][3]] if B[b][3] is not None else []): pred[x].append(b)
        work = sorted(blocks)
        while work:
            b = work.pop(); ins, kind, s, cont = B[b]; o = 0
            for x in s: o |= live.get(x, ALL)
            after = 0 if b in f.noreturn else live.get(cont, ALL)
            if kind == 'bad': o = ALL
            elif f.returns(b): o |= at_return(b)
            elif kind == 'stop': o |= f.out | after
            elif kind == 'call':
                t = f.known(b); o |= (f.pointed | after if f.callee[b] is None else ALL) if t is None else f.USE[t] | (after & ~f.KILL[t])
            n = f.use[b] | passed(b) | (o & ~f.df[b])
            if n != live[b]: live[b] = n; work += pred[b]
        return live

    # ---- registers whose values may still be read, in the whole program
    def liveness(f):
        B = f.B; f.after = {p: ALL if not f.normal[p] else RESULT & (f.out | SAVED) if p in f.outside else 0 for p in f.procs}
        sites = [(b, q, B[b][3], ALL if t is not None else RESULT) for b, t in f.callee.items() if b not in f.noreturn for q in ([t] if t is not None else f.outside if f.closed else ())]
        while True:
            f.at_return = {}
            for b in B:
                if f.returns(b):
                    o = 0 if f.inside[b] else ALL
                    for p in f.inside[b]: o |= f.after[p]
                    f.at_return[b] = o
            # A register that is saved and restored passes through: where its value is read after the return, it has to be right where it is saved. (Callers see to that
            # themselves, but not code that jumps here.)
            passes = {p: 0 for p in f.procs}
            for p in f.procs:
                for b in f.body[p]:
                    if f.returns(b): passes[p] |= f.at_return[b]
            through = {}
            for b in B:
                if f.saved[b]:
                    o = 0
                    for p in f.inside[b]: o |= passes[p]
                    through[b] = f.saved[b] & o
            f.live = f.backwards(B, lambda b: f.at_return[b], lambda b: through.get(b, 0)); again = False
            for b, t, cont, m in sites:
                n = f.after[t] | f.live.get(cont, ALL) & m
                if n != f.after[t]: f.after[t] = n; again = True
            if not again: return

    def returned(f, b):
        """Registers that hold their values from the entry of the procedure at a returning block, whichever procedure it is."""
        o = ALL
        for p in f.inside[b]: o &= f.restored.get((p, b), 0) if f.normal[p] else 0
        return o if f.inside[b] else 0

    def touched(f, p, seen=None):
        """Registers that a procedure or one it calls writes, saved ones included."""
        seen = set() if seen is None else seen; seen.add(p); o = 0
        for b in f.body[p]:
            o |= f.df[b]; t = f.callee.get(b)
            if t is not None and t not in seen: o |= f.touched(t, seen)
        return o
