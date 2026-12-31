"""Numbers of one word in host integer registers.

An SPU has nothing but 128-bit registers, so pointers, counters, flags and table indexes live in word 0 of one. Translated as vectors, each address means taking a word out of a vector
register (3 to 4 cycles) and each load of a number a shuffle by a mask that comes from a table. Here every register r5 gets a companion s5 that always holds its word 0,
computed from the companions of the operands wherever the instruction allows it, and whatever only looks at word 0 (addresses, branches, shift counts, channels) reads the companion.
Both are written out for every instruction; the compiler drops the ones nobody reads. Nothing is approximated: tests/tape compares runs of the game byte for byte.

This works on the text of a translated function, after everything else. Only for the programs in SCALAR, where it was measured to help.
"""
import re
from spu_isa import *
from analyze import CALLS
from floatrun import advance, FAST, COMPARE

SCALAR = {'elf04', 'elf06', 'elf07', 'elf08', 'elf09', 'elf11', 'elf13', 'elf16', 'elf19', 'elf20', 'elf21', 'elf22', 'wws00', 'wws01', 'wws04', 'wws05', 'wws23'}
u = lambda v: f"{v & 0xffffffff:#x}u"
rep8, rep16 = lambda v: (v & 0xff) * 0x01010101, lambda v: (v & 0xffff) * 0x10001

def word0(i, s):
    """C++ for word 0 of the result, from the companions of the operands (s: register -> text); None: it takes the vector."""
    n, a, b, c, t, k = i.name, s(i.ra), s(i.rb), s(i.rc), s(i.rt), i.imm
    S = lambda x: f"(int32_t){x}"; H = lambda x: f"(int32_t)(int16_t){x}"; W = lambda x: f"(uint32_t)(uint16_t){x}"
    if n == 'il': return u(k - 65536 if k & 0x8000 else k)
    if n == 'ilh': return u(rep16(k))
    if n == 'ila': return u(k)
    if n == 'ilhu': return u(k << 16)
    if n == 'iohl': return f"{t} | {u(k)}"
    if n == 'fsmbi': return u(sum(0xff << 8 * j for j in range(4) if k >> 12 + j & 1))
    e = {'a': f"{a} + {b}", 'ai': f"{a} + {u(k)}", 'sf': f"{b} - {a}", 'sfi': f"{u(k)} - {a}", 'and': f"{a} & {b}", 'andc': f"{a} & ~{b}", 'or': f"{a} | {b}", 'orc': f"{a} | ~{b}",
         'xor': f"{a} ^ {b}", 'nand': f"~({a} & {b})", 'nor': f"~({a} | {b})", 'eqv': f"~({a} ^ {b})", 'andi': f"{a} & {u(k)}", 'ori': f"{a} | {u(k)}", 'xori': f"{a} ^ {u(k)}",
         'andhi': f"{a} & {u(rep16(k))}", 'orhi': f"{a} | {u(rep16(k))}", 'xorhi': f"{a} ^ {u(rep16(k))}", 'andbi': f"{a} & {u(rep8(k))}", 'orbi': f"{a} | {u(rep8(k))}", 'xorbi': f"{a} ^ {u(rep8(k))}",
         'ceq': f"0u - ({a} == {b})", 'ceqi': f"0u - ({a} == {u(k)})", 'cgt': f"0u - ({S(a)} > {S(b)})", 'cgti': f"0u - ({S(a)} > {k})", 'clgt': f"0u - ({a} > {b})", 'clgti': f"0u - ({a} > {u(k)})",
         'ceqh': f"eq16({a}, {b})", 'ceqhi': f"eq16({a}, {u(rep16(k))})", 'ceqb': f"eq8({a}, {b})", 'ceqbi': f"eq8({a}, {u(rep8(k))})",
         'mpy': f"(uint32_t)({H(a)} * {H(b)})", 'mpyi': f"(uint32_t)({H(a)} * {k})", 'mpyu': f"{W(a)} * {W(b)}", 'mpyui': f"{W(a)} * {u(k & 0xffff)}", 'mpyh': f"({a} >> 16) * {b} << 16",
         'mpys': f"(uint32_t)({H(a)} * {H(b)} >> 16)", 'mpya': f"(uint32_t)({H(a)} * {H(b)}) + {c}", 'xshw': f"(uint32_t){H(a)}", 'xsbh': f"sx8({a})", 'selb': f"({a} & ~{c}) | ({b} & {c})",
         'fsm': f"0u - ({a} >> 3 & 1)", 'shl': f"shl32({a}, {b})", 'rotm': f"shr32({a}, 0u - {b})", 'rotma': f"sar32({a}, 0u - {b})", 'rot': f"rol32({a}, {b})", 'roti': f"rol32({a}, {k & 31})"}.get(n)
    if e: return e
    m = k & 63; back = -k & 63
    if n == 'shli': return f"{a} << {m}" if m < 32 else "0u"
    if n == 'rotmi': return f"{a} >> {back}" if back < 32 else "0u"
    if n == 'rotmai': return f"(uint32_t)({S(a)} >> {min(back, 31)})"
    if n in ('shlqbyi', 'rotqbyi') and k & (31 if n[0] == 's' else 15) == 0: return a
    if n == 'rotqmbyi': q = -k & 31; return f"{a} >> {q * 8}" if q < 4 else "0u"
    return None

# Operands of which only word 0 counts
B_ONLY = {'rotqby', 'rotqbybi', 'rotqmby', 'rotqmbybi', 'shlqby', 'shlqbybi', 'rotqbi', 'rotqmbi', 'shlqbi', 'cbx', 'chx', 'cwx', 'cdx'}
A_ONLY = {'cbd', 'chd', 'cwd', 'cdd', 'cbx', 'chx', 'cwx', 'cdx', 'fsm', 'fsmh', 'fsmb'}
IN_RUN = re.compile(r"^  (?:hide\((\w+)\); )?V t(\d+) = (.*?);( over\d = .*;)?  // ([0-9a-f]{5}) ")
INSN = re.compile(r"^  r(\d+) = .*;  // ([0-9a-f]{5}) ")
SET = re.compile(r"(?<![\w.])r(\d+) = ([^;]*);")
OP = re.compile(r"\br(\d+)\b")

class Where:
    """Addresses within a block as a sum of register values and a constant, and the quadwords that registers were loaded from."""
    def __init__(w): w.n = 0; w.v = {}; w.quad = {}
    def value(w, r):
        if r not in w.v: w.n += 1; w.v[r] = ((w.n,), 0)
        return w.v[r]
    def add(w, x, y): return (tuple(sorted(x[0] + y[0])), x[1] + y[1])
    def new(w, r): w.v.pop(r, None); w.quad.pop(r, None)
    def ea(w, i): return w.add(w.value(i.ra), ((), i.imm * 16)) if i.name[-1] == 'd' else w.add(w.value(i.ra), w.value(i.rb)) if i.name[-1] == 'x' else ((), absaddr(i) if i.name[-1] == 'a' else pcrel(i))
    def step(w, i):
        n = i.name; r = None
        if n in STORES:
            at = w.ea(i); w.quad = {q: a for q, a in w.quad.items() if a[0] == at[0] and abs(a[1] - at[1]) >= 31}; return # what may have been overwritten is not looked at again
        if n in ('wrch', 'rdch', 'rchcnt', 'sync', 'dsync'): w.quad = {}
        if n in ('lqd', 'lqx', 'lqa', 'lqr'): at = w.ea(i); w.new(i.rt); w.quad[i.rt] = at; return
        if n == 'ai': r = w.add(w.value(i.ra), ((), i.imm))
        elif n == 'a': r = w.add(w.value(i.ra), w.value(i.rb))
        elif n in ('il', 'ila'): r = ((), i.imm - 65536 if n == 'il' and i.imm & 0x8000 else i.imm)
        elif (n == 'ori' or n in ('shlqbyi', 'rotqbyi')) and i.imm == 0:
            r, q = w.value(i.ra), w.quad.get(i.ra); w.new(i.rt); w.v[i.rt] = r
            if q: w.quad[i.rt] = q
            return
        for d in defs(i): w.new(d)
        if r and len(r[0]) < 5: w.v[i.rt] = r

def from_memory(w, i, s):
    """Word 0 of a register that a loaded quadword is turned into: read from local store as what it is, a number of 4, 2 or 1 bytes."""
    q = w.quad.get(i.ra)
    if q is None: return None
    if i.name == 'rotqbyi': k = i.imm & 15; return f"word(ls, p{i.ra} + {k})" if k <= 12 else None
    if i.name != 'rotqby': return None
    by = w.value(i.rb)
    if by == q: return f"word_at(ls, p{i.ra}, {s(i.rb)})"
    if by[0] == q[0] and by[1] - q[1] in (-2, -3): return f"part_at(ls, p{i.ra}, {s(i.rb)})"   # rotated so that its last byte becomes the last of the word
    if by[0] == q[0]: return f"word_at(ls, p{i.ra}, {s(i.rb)})"
    return None

def scalarize(g, f, out, at):
    """Rewrites the lines of one function, out[at:]."""
    lines, w, regs, know, facts = [], Where(), set(), g.constants(f), {}
    run = None                                                         # inside a float run: (register -> its newest value t.., values that hang on float results, registers whose companions are up to date)
    def sc(r): k = facts.get(r); return u(k[1][0]) if k and k[0] == 'c' else f"s{r}"   # constants that a register keeps over blocks and calls are written out
    def plain(x): return re.sub(r"\bh1\(r(\d+)\)", r"(s\1 & 0xffff)", re.sub(r"\bw0\(r(\d+)\)", r"s\1", x))
    def words(x): x = re.sub(r"\bw0\(r(\d+)\)", lambda m: sc(int(m[1])), x); return re.sub(r"\bh1\(r(\d+)\)", lambda m: f"({sc(int(m[1]))} & 0xffff)", x)
    for text in "\n".join(out[at:]).split("\n"):
        if text.startswith("  V r"): regs = {int(r) for r in OP.findall(text)}; lines += [text, "  uint32_t " + ", ".join(f"s{r}, p{r}" for r in sorted(regs)) + ";"]; continue
        if (m := re.match(r"L_([0-9a-f]+):;", text)): w = Where(); facts = dict(know.get(int(m[1], 16), {})); lines.append(text); continue
        if text == "  {" or text.startswith("  { __m128 over"): run = ({}, set(), set()); lines.append(text); continue
        if run and (m := IN_RUN.match(text)):
            # The registers change at the end of the run, the companions at once. What hangs on float results may be computed a second time at the end, so those have none before that.
            cur, soft, done = run; i, n, rhs = g.an.insn[int(m[5], 16)], int(m[2]), m[3]; now = {v: q for q, v in cur.items()}
            def val(x): q = int(x[1:]) if x[0] == "r" else now.get(int(x[1:])); return None if q is None or (x[0] == "t" and int(x[1:]) in soft) else sc(q)
            taint = i.name in FAST or i.name in COMPARE or any(cur.get(q) in soft for q in uses(i) if q in cur)
            args = rhs[rhs.index("(") + 1:-1].split(", ")
            for k in ([1] if i.name in B_ONLY else []) + ([0] if i.name in A_ONLY else []):
                if len(args) > k and re.fullmatch(r"[rt]\d+", args[k]) and (x := val(args[k])): args[k] = f"pref({x})"
            rhs = rhs[:rhs.index("(") + 1] + ", ".join(args) + ")"
            rhs = re.sub(r"\bw0\(([rt]\d+)\)", lambda m: val(m[1]) or m[0], rhs); load = rhs.startswith("ld(ls, ")
            x = None if taint else rhs[2:].split(",")[0] + "u" if rhs.startswith("K(") else f"word(ls, p{i.rt})" if load else word0(i, sc) or from_memory(w, i, sc) or f"w0(t{n})"
            head = f"  p{i.rt} = ({rhs[7:-1]}) & 0x3fff0; " if load else ""
            if load: rhs = f"ld(ls, p{i.rt})"
            copy = f" p{i.rt} = p{i.ra};" if i.name in ('ori', 'shlqbyi', 'rotqbyi') and i.imm == 0 and i.ra in w.quad else ""
            lines.append(f"{'  hide(' + m[1] + ');' if m[1] else ''}{head}  V t{n} = {rhs};{m[4] or ''}{f' s{i.rt} = {x};' if x else ''}{copy}  // {text.split('  // ', 1)[1]}")
            done.discard(i.rt); soft.discard(cur.get(i.rt)); cur[i.rt] = n
            if taint: soft.add(n)
            else: done.add(i.rt)
            w.step(i); advance(facts, i, g.constant); continue
        if run and text.startswith("  if (beyond<") : lines.append(text); continue # reads the registers as they were
        if run and text.startswith("  else {"): lines.append(text); continue
        if run and text.startswith("  r") and text.endswith(" }"):
            lines.append(SET.sub(lambda m: m[0] if int(m[1]) in run[2] else f"{m[0]} s{m[1]} = w0(r{m[1]});", text)); run = None; continue
        m = INSN.match(text); i = g.an.insn[int(m[2], 16)] if m else None
        if m and i.name not in CALLS:
            body, note = text.split(";  // ", 1); lhs, rhs = body.split(" = ", 1); s = word0(i, sc) or from_memory(w, i, sc); pre = ""
            if i.name in B_ONLY or i.name in A_ONLY:
                f, args = rhs.split("(", 1); args = args[:-1].split(", ")
                if i.name in A_ONLY and OP.fullmatch(args[0]): args[0] = f"pref({sc(int(args[0][1:]))})"
                if i.name in B_ONLY and len(args) > 1 and OP.fullmatch(args[1]): args[1] = f"pref({sc(int(args[1][1:]))})"
                rhs = f"{f}({', '.join(args)})"
            if rhs.startswith("K("): s = rhs[2:].split(",")[0] + "u"
            elif rhs.startswith("ld(ls, "): ea = rhs[7:-1]; pre = f"  p{i.rt} = ({ea}) & 0x3fff0; "; rhs = f"ld(ls, p{i.rt})"; s = f"word(ls, p{i.rt})"
            pre, rhs = words(pre), words(rhs)
            copy = f" p{i.rt} = p{i.ra};" if i.name in ('ori', 'shlqbyi', 'rotqbyi') and i.imm == 0 and i.ra in w.quad else ""
            # The companion first: it may read the old value of the register it replaces.
            lines.append(f"{pre}  {{ const uint32_t n = {s}; {lhs.strip()} = {rhs}; s{i.rt} = n; }}{copy}  // {note}" if s else f"{pre}{lhs} = {rhs}; s{i.rt} = w0(r{i.rt});  // {note}")
            w.step(i); advance(facts, i, g.constant); continue
        code, mark, note = text.partition("  // ")
        pcs = re.match(r"([0-9a-f]{5}) ", note); j = g.an.insn.get(int(pcs[1], 16)) if pcs else None
        if j and code.strip() and j.name in STORES | {'wrch', 'rdch', 'rchcnt', 'sync', 'dsync'}: w.step(j)
        code = re.sub(r"wrch\(c, (\d+), r(\d+)\)", lambda m: f"wrch(c, {m[1]}, pref({sc(int(m[2]))}))", words(code)) if j else plain(code) # (without an address: the second look at a float run, which goes back to registers as they were before it)
        for r, _ in SET.findall(code): w.new(int(r))                   # float runs, calls: known again from here on
        if j and re.match(r"  V t\d+ = ", code):                       # inside a float run the registers change at its end, but later instructions of the run are not looked at either
            for d in defs(j): w.new(d)
        if "spu_call" in code or "spu_stop" in code: w = Where()
        if j and j.name not in CALLS and (code.strip() or j.name in COND_BR): advance(facts, j, g.constant)
        code = SET.sub(lambda m: f"{m[0]} s{m[1]} = {m[2][5:-1] if m[2].startswith('pref(') and m[2][5:-1].startswith('0x') else f'w0(r{m[1]})'};" if int(m[1]) in regs else m[0], code)
        lines.append(code + mark + note)
    out[at:] = ["\n".join(lines)]
