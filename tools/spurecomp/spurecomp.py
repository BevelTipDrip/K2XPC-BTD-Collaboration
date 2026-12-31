"""SPU static recompiler: every SPU program inside the Killzone 2 EBOOT -> C++.

usage: spurecomp.py <EBOOT.elf> <output dir> [program ...] [--jobs N]
"""
import os, re, sys, json, struct, collections, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # embedded Python (K2XPC) does not add the script's folder
from spu_isa import *
from programs import scan
from analyze import Analysis, HALTS, CALLS, END, PAD
from scalar import SCALAR, scalarize
from regflow import RegFlow, ALL, SAVED, CLOBBERED, HANDED
from floatrun import Plan, advance, bound, is_mask, FAST, COMPARE

INSNS_PER_FILE = 4000
# Computed jumps into straight-line code (Duff's device) that no pointer or table reveals:
# program -> link addresses. spursjob 0xfc enters its crt bss-clear loop at 0x114 + 4*n.
EXTRA_ENTRIES = {'spursjob': range(0x114, 0x134, 4)}
# policy0 (WWS job manager) writes a block of 76 stqa (then 76 lqa) instructions to 0x3fec0 and calls it to
# save and restore $0..$75. The generated words are a fixed function of a template quadword, so they are
# translated here: pc of the brasl -> address of the template.
GENERATED_CALLS = {'policy0': {0xa80: 0xa40, 0xacc: 0xad0}}

# Functions written for the PC by hand (runtime/include/kz/spu_native.h): (SHA-1 of the program, address) -> name. The translated one is kept as f_X_steps for what the native one refuses.
# No register that such a function leaves behind may be used by its callers. For another version of the program the hash differs, and the translation is used as ever.
def MOPP(*a): return "mopp<kz::native::MoppAddresses{" + ", ".join(map(hex, a)) + "}, &f_%05x, &f_%05x>" % a[4:]
def TREE(*a): return "tree<kz::native::TreeAddresses{" + ", ".join(map(hex, a)) + "}, &f_%05x>" % a[4]
WWS03, ELF01 = 'f79ed4f610080face9a146a0a8c2bd0a29eddc6b', 'dab3419822f11206943622278a355fbe13e2cca3'
NATIVE = {('6c443a55cf7be935845a6a16e6844fab1f64ea08', 0x54c0): 'skin3',                                                    # wws23 Anim.Skinning
          ('d8bc14f3ab44e49c8694cbd74abbe86f24a5ea34', 0xc9c8): MOPP(0xc9c8, 0x10ef0, 0x11ad0, 0x11640, 0x76f0, 0x107f8),   # wws04 raycasts: the walk through the level's collision tree
          ('8b071a7749a4fc62e6629ce39b5f7de291af86c5', 0x15860): MOPP(0x15860, 0x19500, 0x19c90, 0x19d00, 0xe070, 0x13a00), # elf04 physics: the same
          ('d8bc14f3ab44e49c8694cbd74abbe86f24a5ea34', 0x6c58): TREE(0x6c58, 0x10ef0, 0x11a40, 0x11af0, 0x107f8),            # wws04: a line through the game's own tree of boxes
          ('8b071a7749a4fc62e6629ce39b5f7de291af86c5', 0xd5d8): TREE(0xd5d8, 0x19500, 0x1a100, 0x1a1a0, 0x13a00),           # elf04: the same
          ('23721ced42579923d83dcb1c38418fe6d734bb69', 0x3f80): 'lights_first<&f_0d098, &f_11c50>',                                    # elf08 geometry: starts the lights and shadows first
          ('fbd896b80062a44e6883c140fad79eb1e8d59767', 0x44b0): 'light<&f_044b0_steps>',                                               # wws05 light probes: what stands still keeps its light
          ('9de83b69cfa0a4d83a54951134760b857b53a097', 0x4800): 'resample',                                                    # elf19 sound mixer: the change of pitch
          ('23721ced42579923d83dcb1c38418fe6d734bb69', 0xabc8): 'Halves<&f_0abc8_steps, &f_08f38, &f_05310, &f_06c60>::run',           # and does its long loop on two threads
          (ELF01, 0xcda8): 'hull_support<&f_10c10>', (ELF01, 0xd120): 'hull_corners<&f_10c10>',                                  # elf01 physics: the corners of a convex body
          (WWS03, 0x6fb8): 'ParticleHalves<&f_0a838, &f_06fb8_steps>::begin',                                                  # wws03 particle manager: the same for its loop
          (WWS03, 0xb768): 'ParticleHalves<&f_0a838, &f_06fb8_steps>::hand', (WWS03, 0x7b88): 'ParticleHalves<&f_0a838, &f_06fb8_steps>::end'}

# Native code within a function: a macro of spu_native.h at the head of a block, which goes on at another one or falls into the translation (0: at the function's, for what the others share).
NATIVE_AT = {('96e0abc037c9c5b63629bdc6491e2c108ca25026', 0x08fd0): {0: 'KZ_PORTALS_HEAD', 0x09148: 'KZ_PORTALS_ITEMS', 0x09368: 'KZ_PORTALS_ZONES', 0x09ae0: 'KZ_PORTALS_CLEAR', 0x0a238: 'KZ_PORTALS_PART'}, # elf13 visible surfaces: the loop over the things of the scene
             ('d8bc14f3ab44e49c8694cbd74abbe86f24a5ea34', 0x049a0): {0: 'KZ_RAYS_HEAD(f_049a0, 0x49a0, 0x4508, 0x11af0, 0x4000)', 0x04d38: 'KZ_RAYS_FIRST(L_04de0)', 0x04f30: 'KZ_RAYS_SECOND(L_051f0)', 0x0520c: 'KZ_RAYS_END'}, # wws04 raycasts: both lists, one item after the other
             ('8b071a7749a4fc62e6629ce39b5f7de291af86c5', 0x04a58): {0: 'KZ_RAYS_HEAD(f_04a58, 0x4a58, 0x3470, 0x1a1a0, 0x3000)', 0x04df0: 'KZ_RAYS_FIRST(L_04e98)', 0x04fe8: 'KZ_RAYS_SECOND(L_052a8)', 0x052c4: 'KZ_RAYS_END'}, # elf04, the same function in a physics step
             ('dab3419822f11206943622278a355fbe13e2cca3', 0x15688): {0: 'KZ_TRIANGLES_HEAD', 0x16448: 'KZ_TRIANGLES_NEW', 0x159f0: 'KZ_TRIANGLES_NEXT', 0x15ab0: 'KZ_TRIANGLES_DONE', 0x16a80: 'KZ_TRIANGLES_END', 'calls': 'KZ_TRIANGLES_CALL'}, # elf01 collisions: a body against a piece of a level
             ('dab3419822f11206943622278a355fbe13e2cca3', 0x1af38): {0: 'KZ_KNOWN_CALL'}} # and how far two bodies are apart

def generated_words(p, template):
    """Mirrors the loop at policy0:0xa60: word = template - n * 0x804, stored downwards from 0x3ffe0."""
    out = {}
    for n in range(1, 20):
        for k in range(4):
            out[0x3fec0 + 0x130 - 16 * n + 4 * k] = p.word(template + 4 * k) - 0x804 * n & 0xffffffff
    return [out[a] for a in sorted(out)], sorted(out)

TWO = set("""a ah sf sfh cg bg mpy mpyu mpyh mpys mpyhh mpyhhu avgb absdb sumb andc orc nand nor eqv shl rotm rotma rot
shlh rothm rotmah roth rotqby rotqbybi rotqmby rotqmbybi shlqby shlqbybi rotqbi rotqmbi shlqbi cbx chx cwx cdx ceq ceqh
ceqb cgt cgth cgtb clgt clgth clgtb fa fs fm fcgt fcmgt fceq fcmeq fi dfcgt dfceq dfcmgt dfcmeq""".split())
TWO_T = set("addx sfx cgx bgx mpyhha mpyhhau".split())
ONE = set("clz cntb xsbh xshw xswd orx gb gbh gbb fsm fsmh fsmb frest frsqest".split())
IMM = set("""ai ahi sfi sfhi mpyi mpyui andi andhi andbi ori orhi orbi xori xorhi xorbi shli rotmi rotmai roti shlhi rothmi
rotmahi rothi rotqbyi rotqmbyi shlqbyi rotqbii rotqmbii shlqbii cbd chd cwd cdd ceqi ceqhi ceqbi cgti cgthi cgtbi clgti
clgthi clgtbi""".split())
RENAME = {'and': 'and_', 'or': 'or_', 'xor': 'xor_'}
PLAIN_MASK = {'cbd', 'chd', 'cwd', 'cdd', 'cbx', 'chx', 'cwx', 'cdx'}
MASK = lambda rs: sum(1 << r for r in set(rs))
bits = lambda m: [r for r in range(128) if m >> r & 1]
h = lambda v: f"0x{v & 0xffffffff:x}"

class Gen:
    def __init__(g, p):
        g.p, g.an = p, Analysis(p)
        g.unhandled = collections.Counter()
        g.const_loads = 0
        an = g.an
        g.extra = [a for a in EXTRA_ENTRIES.get(p.name, ()) if a in an.insn]
        g.build_blocks()
        g.partition()
        g.find_ro()
        g.fn_ids = {f: k for k, f in enumerate(sorted(g.funcs))}
        g.special_calls = GENERATED_CALLS.get(p.name, {})
        # Registers that stay in host variables across calls. Not for programs with computed jumps to unknown places (the job manager).
        g.flow = RegFlow(g, False) if FLOW and p.kind in ('elf', 'wws') and (not an.unresolved or p.name in HANDED) else None
        if g.flow and g.flow.odd: g.flow = None
        if g.flow: g.plan()

    # ---- control flow
    def succ(g, a):
        """Block starting at a: (instructions, kind, direct successors, continuation)."""
        an, out = g.an, []
        while True:
            i = an.insn.get(a)
            if i is None: return out, 'bad', [], None
            out.append(i)
            n = i.name
            # Absolute branches in relocatable code would leave the module; none of the programs has one.
            if g.p.pic and n in ('bra', 'brasl'): raise SystemExit(f"{g.p.name}:{a:x}: absolute branch in relocatable code")
            if n in ('brsl', 'brasl') and target(i) == a + 4: pass
            elif n in CALLS or n in ('stop', 'stopd') or n in HALTS:
                kind = 'call' if n in CALLS else 'halt' if n in HALTS else 'stop'
                return out, kind, [a + 4] if n in HALTS else [], a + 4
            elif n in ('br', 'bra'): return out, 'br', [target(i)], None
            elif n == 'bi':
                if a in an.const_br: return out, 'cbi', [an.const_br[a]], None
                if a in an.jumps: return out, 'table', sorted(set(an.jumps[a])), None
                return out, 'bi', [], None
            elif n == 'iret': return out, 'bi', [], None
            elif n in COND_BR: return out, 'cond', [target(i), a + 4], None
            elif n in IND_COND: return out, 'icond', [a + 4] + ([an.const_br[a]] if a in an.const_br else []), None
            a += 4
            if a in g.leaders: return out, 'fall', [a], None

    def build_blocks(g):
        an = g.an
        g.leaders = set(an.leaders) | an.taken | set(g.extra) | {i.pc + 4 for i in an.insn.values() if i.name in HALTS}
        g.leaders = {a for a in g.leaders if a in an.insn}
        g.blocks = {a: g.succ(a) for a in sorted(g.leaders)}

    def partition(g):
        """Assigns every block to exactly one function; blocks shared by functions become functions."""
        an = g.an
        funcs = {f for f in an.roots | an.call_targets if f in an.insn}
        while True:
            owners = {}
            for f in sorted(funcs):
                work, seen = [f], set()
                while work:
                    b = work.pop()
                    if b in seen or b not in g.blocks or (b in funcs and b != f): continue
                    seen.add(b)
                    _, _, s, cont = g.blocks[b]
                    work += s
                    if cont is not None: work.append(cont)
                for b in seen: owners.setdefault(b, set()).add(f)
            new = set()
            for b, o in owners.items():
                if len(o) < 2: continue
                # b is a head if it is entered from a block that not all owners share
                for q in g.preds_of(b):
                    if q in owners and owners[q] != o: new.add(b); break
                else:
                    if b in funcs: new.add(b)
            new -= funcs
            if not new:
                shared = [b for b, o in owners.items() if len(o) > 1]
                if shared: new = {min(shared)}
            if not new:
                left = [b for b in sorted(g.blocks) if b not in owners]
                if not left: break
                new = {left[0]}
            funcs |= new
        g.funcs = {f: [] for f in funcs}
        g.owner = {}
        for b, o in owners.items():
            f = next(iter(o)); g.owner[b] = f; g.funcs[f].append(b)
        for f in g.funcs: g.funcs[f].sort()
        e = set(funcs) | an.taken | set(g.extra)
        for b, (ins, kind, s, cont) in g.blocks.items():
            if cont is not None: e.add(cont)
            if kind in ('cbi', 'icond') and ins[-1].word & 0xc0000: e.update(s)
        g.enterable = {a for a in e if a in g.blocks}

    def preds_of(g, b):
        if not hasattr(g, 'pred'):
            g.pred = collections.defaultdict(set)
            for a, (_, _, s, cont) in g.blocks.items():
                for x in s + ([cont] if cont is not None else []): g.pred[x].add(a)
        return g.pred[b]

    def find_ro(g):
        """Local store ranges whose contents are compile-time constants."""
        p, an = g.p, g.an
        g.stored = {v for a, (k, v) in an.facts.items() if an.insn[a].name.startswith('st')}
        g.ro = []
        if p.kind == 'elf': g.ro = list(p.ro)
        elif p.kind == 'wws':
            # .rodata ends where .data starts: ctors - sizeof(.data). crt0 loads the ctors address into $80.
            for a in range(p.entry, p.entry + 0x80, 4):
                i = an.insn.get(a)
                if i and i.name == 'ila' and i.rt == 80:
                    data = struct.unpack_from('>I', p.image, 0x1c)[0]
                    g.ro = [(p.base + 0x30, i.imm - data & ~15)]; break

    def constant(g, a):
        f = g.an.facts.get(a)
        if not f: return None
        kind, ea = f
        if kind != ('rel' if g.p.pic else 'abs') or ea in g.stored: return None
        if not any(b <= ea and ea + 16 <= e for b, e in g.ro): return None
        if any(ea + k in g.an.insn for k in (0, 4, 8, 12)): return None
        w = [g.p.word(ea + k) for k in (0, 4, 8, 12)]
        return None if None in w else w

    # ---- emission
    def addr(g, a): return f"(B + {h(a)})" if g.p.pic else h(a)

    def expr(g, i, plain):
        """C++ statement for a straight-line instruction. Estimate and interpolation of the same value become one step."""
        pair = g.est.get(i.rb) if i.name == 'fi' and not STEPS else None
        e = f"r{i.rt} = {pair[0]}(r{i.ra});" if pair and pair[1] == i.ra else g.expr1(i, plain)
        for r in defs(i): g.est = {k: v for k, v in g.est.items() if k != r and v[1] != r}
        if i.name in ('frest', 'frsqest') and i.rt != i.ra: g.est[i.rt] = ('recip' if i.name == 'frest' else 'rsqrt', i.ra)
        return e

    est, facts = {}, {}
    def expr1(g, i, plain):
        n, t, a, b = i.name, f"r{i.rt}", f"r{i.ra}", f"r{i.rb}"
        fn = RENAME.get(n, n)
        # A control word known to be constant, usually loaded into a register before a loop: written out, so that the compiler can pick the one host instruction that does it. The general form takes a dozen.
        known = lambda r: g.facts.get(r) if g.facts.get(r) and g.facts[r][0] == 'c' else None
        const = lambda c: f"K({', '.join(h(x) for x in c[1])})"
        if n in ('shufb', 'selb') and known(i.rc): return f"{t} = {n}({a}, {b}, {const(known(i.rc))});"
        if n in ('rotqby', 'shlqby', 'rotqmby') and known(i.rb): return f"{t} = {n}i({a}, {known(i.rb)[1][0] & 31});"
        if n in ('lnop', 'nop', 'hbr', 'hbra', 'hbrr'): return None
        if n in TWO or n in RENAME: return f"{t} = {fn}({a}, {b});"
        if n in TWO_T: return f"{t} = {fn}({a}, {b}, {t});"
        if n in ONE: return f"{t} = {fn}({a});"
        if n in IMM: return f"{t} = {fn}({a}, {i.imm});"
        if n in ('mpya', 'fma', 'fms', 'fnms', 'selb'): return f"{t} = {fn}({a}, {b}, r{i.rc});"
        if n == 'shufb': return f"{t} = {'shufb_plain' if i.rc in plain else 'shufb'}({a}, {b}, r{i.rc});"
        if n in ('il', 'ilh'): return f"{t} = {n}({i.imm - 65536 if i.imm & 0x8000 else i.imm});"
        if n in ('ilhu', 'fsmbi', 'ila'): return f"{t} = {n}({h(i.imm)});"
        if n == 'iohl': return f"{t} = iohl({t}, {h(i.imm)});"
        if n in ('cflts', 'cfltu', 'csflt', 'cuflt'):
            s = (173 if n[0:3] == 'cfl' else 155) - i.imm
            if not 0 <= s <= 127: return g.unsupported(i)
            return f"{t} = {n}<{s}>({a});"
        if n[0] == 'l' or n[0:2] == 'st':
            if n in ('lqd', 'stqd'): ea = f"w0({a}) + {i.imm * 16}" if i.imm else f"w0({a})"
            elif n in ('lqx', 'stqx'): ea = f"w0({a}) + w0({b})"
            elif n in ('lqa', 'stqa'): ea = h(absaddr(i))
            else: ea = g.addr(pcrel(i))
            if n[0] == 's': return f"st(ls, {ea}, {t});"
            k = g.constant(i.pc)
            if k:
                g.const_loads += 1
                return f"{t} = K({', '.join(h(x) for x in k)});"
            return f"{t} = ld(ls, {ea});"
        if n in ('brsl', 'brasl'): return f"{t} = pref({g.addr(i.pc + 4)});"
        if n in ('dfa', 'dfs', 'dfm'): return f"{t} = {n}(c, {a}, {b});"
        if n in ('dfma', 'dfms', 'dfnms', 'dfnma'): return f"{t} = {n}(c, {a}, {b}, {t});"
        if n in ('fesd', 'frds'): return f"{t} = {n}(c, {a});"
        if n == 'fscrrd': return f"{t} = fscrrd(c);"
        if n == 'fscrwr': return f"fscrwr(c, {a});"
        if n in ('rdch', 'rchcnt'): return f"{t} = {n}(c, {i.ra});"
        if n == 'wrch': return f"wrch(c, {i.ra}, {t});"
        if n == 'sync': return "fence();"
        if n == 'dsync': return "order();"                             # local store and channels of one SPU are one host thread here
        return g.unsupported(i)

    def unsupported(g, i):
        g.unhandled[i.name] += 1
        return None

    FLOAT = {'fa', 'fs', 'fm', 'fma', 'fms', 'fnms', 'fceq', 'fcmeq', 'cflts', 'cfltu', 'fesd'}
    def denormal_consts(g, blocks):
        """Registers that some instruction of the function sets to a constant with a denormal word. The compiler
        folds float operations on constants without flushing denormals, so those operands are made opaque."""
        out = set()
        den = lambda w: w & 0x7fffffff and not w & 0x7f800000
        for b in blocks:
            for i in g.blocks[b][0]:
                if i.name in ('il', 'ila', 'ilhu', 'ilh', 'iohl'):
                    v = {'ilhu': i.imm << 16, 'ilh': i.imm << 16 | i.imm}.get(i.name, i.imm)
                    if den(v) or i.name == 'iohl': out.add(i.rt)
                elif i.name == 'fsmbi' and i.imm: out.add(i.rt)
                elif i.pc in g.an.facts and i.name[0] == 'l':
                    if any(den(w) for w in g.constant(i.pc) or ()): out.add(i.rt)
        return out

    # ---- registers around calls, with what regflow.py knows
    def plan(g):
        """For every block: dirty (registers newer in host variables than in the context), lv (registers its code needs in host variables), and what its end does:
        pre (stored before leaving), keep (stays in host variables over the call although the context has an old value), reload (read back after the call)."""
        F, B = g.flow, g.blocks
        g.dirty, g.lv, g.pre, g.keep, g.reload = {}, {}, {}, {}, {}
        for f, blocks in g.funcs.items():
            own = set(blocks); dirty = {b: 0 for b in blocks}; work = list(blocks)
            def end(b, m):
                """(pre, keep, reload mask, blocks of this function that follow, dirty registers there)"""
                ins, kind, s, cont = B[b]; i = ins[-1] if ins else None
                if kind in ('call', 'stop'):
                    after = 0 if b in F.noreturn else F.live.get(cont, ALL); t = F.callee.get(b)
                    if kind == 'stop' or i.pc in g.special_calls or i.name == 'bisled' or i.word & 0xc0000 and target(i) is None or (t is None and not F.compiled): pre, mod = m, ALL
                    elif t is None: pre, mod = m & (F.pointed | 2 | after & CLOBBERED), CLOBBERED
                    elif F.known(b) is None: pre, mod = m, ALL
                    else: mod = F.MOD[t]; pre = m & (F.USE[t] | 2 | after & mod & ~F.KILL[t])
                    if cont not in own or b in F.noreturn: return m if kind == 'stop' or pre == m else m & (pre | after), 0, 0, [], 0
                    keep = m & ~pre & ~mod & after; return pre, keep, mod, [cont], keep
                pre = 0
                if kind == 'bad' or (kind in ('bi', 'icond') and (F.returns(b) and not g.normal_return(b) or i.name == 'iret')): pre = m
                elif F.returns(b): pre = m & (F.at_return[b] | 2)
                if kind in ('cbi', 'bi', 'icond') and i.word & 0xc0000: pre = m        # interrupts are enabled: the handler may run, and the function go on from the context
                for x in s:
                    if x not in own: pre |= m & (F.live.get(x, ALL) | 2)
                return pre, 0, 0, [x for x in s if x in own], m
            ends = {}
            while work:
                b = work.pop(); ends[b] = e = end(b, dirty[b] | F.df[b])
                for x in e[3]:
                    if e[4] & ~dirty[x]: dirty[x] |= e[4]; work.append(x)
            use = {}
            for b in blocks:
                u = d = 0
                for i in g.insns(b): u |= MASK(uses(i)) & ~d; d |= MASK(defs(i))
                use[b] = u
            lv = {b: 0 for b in blocks}; pred = collections.defaultdict(list)
            for b in blocks:
                for x in ends[b][3]: pred[x].append(b)
            work = list(reversed(blocks))
            while work:
                b = work.pop(); pre, keep, mod, follow, _ = ends[b]; o = pre
                for x in follow: o |= lv[x] & ~mod
                n = use[b] | (o & ~F.df[b])
                if n != lv[b]: lv[b] = n; work += pred[b]
            for b in blocks:
                pre, keep, mod, follow, _ = ends[b]; g.dirty[b], g.lv[b], g.pre[b], g.keep[b] = dirty[b], lv[b], pre, keep
                g.reload[b] = lv[follow[0]] & mod if mod and follow else 0
        # At a return, a register that came back from the frame needs no store if nothing in the procedure stored another value of it.
        flushed = {p: 0 for p in F.procs}
        for p in F.procs:
            for b in F.body[p]:
                if not F.returns(b): flushed[p] |= g.pre[b]
                else:
                    for x in B[b][2]:
                        if g.owner.get(x) != g.owner[b]: flushed[p] |= (g.dirty[b] | F.df[b]) & (F.live.get(x, ALL) | 2)
        # ... and nothing in what it calls: a callee stores it at its return only if one of its own callers may read it.
        again = True; left = {p: 0 for p in F.procs}                   # left: registers whose place in the context may hold something else after the procedure
        while again:
            again = False
            for p in F.procs:
                o = flushed[p]; always = ALL
                for b in F.body[p]:
                    t = F.known(b) if b in F.callee else None
                    if t is not None: o |= left[t]
                    if F.returns(b): always &= g.pre[b]
                flushed[p] = o; o &= ~always & ALL
                if o != left[p]: left[p] = o; again = True
        g.skip = {}
        for b in B:
            if F.returns(b) and g.normal_return(b) and not B[b][0][-1].word & 0xc0000:
                o = 0
                for p in F.inside[b]: o |= flushed[p]
                g.skip[b] = g.pre[b] & F.returned(b) & ~o & ~2; g.pre[b] &= ~g.skip[b]

    def normal_return(g, b): return bool(g.flow.inside[b]) and all(g.flow.normal[p] for p in g.flow.inside[b])

    def emit_function(g, f, out):
        if g.flow: return g.emit_flow(f, out)
        p, an = g.p, g.an
        blocks = g.funcs[f]
        own = set(blocks)
        B = g.blocks
        g.opaque = g.denormal_consts(blocks); know = g.constants(f)
        use, df = {}, {}
        for b in blocks:
            u = d = 0
            for i in g.insns(b):
                u |= MASK(uses(i)) & ~d; d |= MASK(defs(i))
            use[b], df[b] = u, d
        # Registers possibly newer in locals than in the context, at block entry.
        dirty = {b: 0 for b in blocks}
        edges = {b: [s for s in B[b][2] if s in own] for b in blocks}
        work = list(blocks)
        while work:
            b = work.pop()
            o = dirty[b] | df[b]
            for s in edges[b]:
                if o & ~dirty[s]: dirty[s] |= o; work.append(s)
        def leaves(b):
            ins, kind, s, cont = B[b]
            return kind in ('call', 'stop', 'bi', 'icond', 'table', 'halt', 'bad') or any(x not in own for x in s) or \
                (kind == 'cbi' and ins[-1].word & 0xc0000)
        end_use = {b: (dirty[b] | df[b]) if leaves(b) else 0 for b in blocks}
        live = {b: 0 for b in blocks}
        pred = collections.defaultdict(list)
        for b in blocks:
            for s in edges[b]: pred[s].append(b)
        work = list(reversed(blocks))
        while work:
            b = work.pop()
            o = end_use[b]
            for s in edges[b]: o |= live[s]
            n = use[b] | (o & ~df[b])
            if n != live[b]: live[b] = n; work += pred[b]
        entries = [b for b in blocks if b in g.enterable]
        regs = 0
        for b in blocks: regs |= use[b] | df[b] | live[b]
        w = out.append
        w(f"uint32_t f_{f:05x}(SpuContext& c, uint8_t* ls, uint32_t pc) {{")
        if regs: w("  V " + ", ".join(f"r{r}" for r in bits(regs)) + ";")
        if p.pic: w("  const uint32_t B = c.bias;")
        others = [e for e in entries if e != f]
        key = "(pc - B)" if p.pic else "pc"
        if others:
            w(f"  if ({key} != {h(f)}) [[unlikely]] switch ({key}) {{")
            for e in others: w(f"    case {h(e)}: goto E_{e:05x};")
            w("  }")
        else: w("  (void)pc;")
        def flush(m): return " ".join(f"c.r[{r}] = r{r};" for r in bits(m))
        def jump(t, m):
            """Transfer to link address t with dirty registers m."""
            if t in own: return f"goto L_{t:05x};"
            fl = flush(m)
            if t in g.owner: return f"{{ {fl} [[clang::musttail]] return f_{g.owner[t]:05x}(c, ls, {g.addr(t)}); }}"
            return f"{{ {fl} return {g.addr(t)}; }}"
        def stub(e):
            w(f"E_{e:05x}: " + " ".join(f"r{r} = c.r[{r}];" for r in bits(live[e])) + f" goto L_{e:05x};")
        def resume(cont):
            if cont in own: w(f"  goto E_{cont:05x};")
            else: w(f"  return {g.addr(cont)};")
        w(f"  goto E_{f:05x};")
        for e in entries: stub(e)
        for b in blocks:
            ins, kind, s, cont = B[b]
            w(f"L_{b:05x}:;")
            m = dirty[b] | df[b]
            plain = set(); g.est = {}; g.facts = dict(know.get(b, {}))
            last = ins[-1] if ins else None
            body = ins if kind in ('fall', 'bad') else ins[:-1]
            g.emit_body(body, plain, w)
            if kind == 'bad':
                w(f"  {flush(m)} spu_fatal(c, {g.addr(ins[-1].pc + 4 if ins else b)}, \"undecodable instruction\");")
                continue
            if kind == 'fall': w("  " + jump(s[0], m)); continue
            i, pc = last, last.pc
            w(f"  // {pc:05x} {text(i)}")
            if g.polls(b, ins, s): w("  poll();")
            inten = i.word & 0xc0000
            if kind == 'br': w("  " + jump(s[0], m))
            elif kind == 'cond':
                v = f"w0(r{i.rt})" if i.name in ('brz', 'brnz') else f"h1(r{i.rt})"
                w(f"  if ({v} {'==' if i.name.endswith('hz') or i.name == 'brz' else '!='} 0) {jump(s[0], m)}")
                w("  " + jump(s[1], m))
            elif kind == 'halt':
                arg = f"r{i.ra}, " + (str(i.imm) if i.form == 'ri10' else f"r{i.rb}")
                w(f"  if ({i.name}({arg})) [[unlikely]] {{ {flush(m)} return spu_halt(c, {g.addr(pc)}); }}")
                w("  " + jump(s[0], m))
            elif kind == 'cbi':
                if inten == 0x80000: w("  c.int_enabled = 0;")
                if inten == 0x40000:
                    w(f"  c.int_enabled = 1; if (c.int_pending) [[unlikely]] {{ {flush(m)} return spu_interrupts_enabled(c, {g.addr(s[0])}); }}")
                w("  " + jump(s[0], m))
            elif kind == 'table':
                w(f"  {{ uint32_t t = w0(r{i.ra}) & 0x3fffc; switch (t{' - B' if p.pic else ''}) {{")
                for x in s: w(f"    case {h(x)}: {jump(x, m)}")
                w(f"  }} {flush(m)} return t; }}")
            elif kind == 'bi':
                if i.name == 'iret': w(f"  {{ {flush(m)} uint32_t t = c.srr0 & 0x3fffc;")
                else: w(f"  {{ uint32_t t = w0(r{i.ra}) & 0x3fffc; {flush(m)}")
                if inten == 0x80000: w("    c.int_enabled = 0;")
                if inten == 0x40000: w("    c.int_enabled = 1; if (c.int_pending) [[unlikely]] return spu_interrupts_enabled(c, t);")
                w("    return t; }")
            elif kind == 'icond':
                v = f"w0(r{i.rt})" if i.name in ('biz', 'binz') else f"h1(r{i.rt})"
                w(f"  if ({v} {'==' if i.name in ('biz', 'bihz') else '!='} 0) {{")
                if inten == 0x80000: w("    c.int_enabled = 0;")
                if len(s) > 1:
                    if inten == 0x40000:
                        w(f"    c.int_enabled = 1; if (c.int_pending) [[unlikely]] {{ {flush(m)} return spu_interrupts_enabled(c, {g.addr(s[1])}); }}")
                    w("    " + jump(s[1], m))
                else:
                    w(f"    uint32_t t = w0(r{i.ra}) & 0x3fffc; {flush(m)}")
                    if inten == 0x40000: w("    c.int_enabled = 1; if (c.int_pending) [[unlikely]] return spu_interrupts_enabled(c, t);")
                    w("    return t;")
                w("  }")
                w("  " + jump(s[0], m))
            elif kind == 'stop':
                sig = i.imm if i.name == 'stop' else 0x3fff
                w(f"  {flush(m)} {{ uint32_t n = spu_stop(c, {h(sig)}, {g.addr(pc)}, {g.addr(cont)}); if (n != {g.addr(cont)}) return n; }}")
                resume(cont)
            elif kind == 'call':
                if pc in GENERATED_CALLS.get(p.name, ()):
                    w(f"  r{i.rt} = pref({g.addr(pc + 4)});")
                    words, at = generated_words(p, GENERATED_CALLS[p.name][pc])
                    m2 = m
                    for x, q in zip(words, at):
                        j = decode(x, q); assert j and j.name in ('stqa', 'lqa'), hex(x)
                        g.emit_insn(j, set(), w)
                    w(f"  {flush(m)}"); resume(cont); continue
                if i.name == 'bisled':
                    g.unsupported(i); w(f"  {flush(m)} spu_fatal(c, {g.addr(pc)}, \"unhandled bisled\");"); continue
                if i.name == 'bisl':
                    w(f"  {{ uint32_t t = w0(r{i.ra}) & 0x3fffc; r{i.rt} = pref({g.addr(cont)}); {flush(m)}")
                    if inten == 0x80000: w("    c.int_enabled = 0;")
                    if inten == 0x40000: w("    c.int_enabled = 1; if (c.int_pending) [[unlikely]] return spu_interrupts_enabled(c, t);")
                    call = f"spu_call_indirect(c, ls, t, {g.addr(cont)})"
                else:
                    t = target(i)
                    w(f"  {{ r{i.rt} = pref({g.addr(cont)}); {flush(m)}")
                    if t in g.owner: call = f"spu_call(c, ls, &f_{g.owner[t]:05x}, {g.addr(t)}, {g.addr(cont)})"
                    else: call = f"spu_call_indirect(c, ls, {g.addr(t)}, {g.addr(cont)})"
                w(f"    uint32_t n = {call}; if (n != {g.addr(cont)}) [[unlikely]] return n; }}")
                resume(cont)
        w("}\n")

    def emit_flow(g, f, out):
        p, F, B, blocks = g.p, g.flow, g.blocks, g.funcs[f]
        own = set(blocks); g.opaque = g.denormal_consts(blocks); know = g.constants(f); w = out.append
        regs = 0
        for b in blocks: regs |= F.df[b] | g.lv[b] | (MASK(sum((uses(i) for i in g.insns(b)), ())))
        w(f"uint32_t f_{f:05x}(SpuContext& c, uint8_t* ls, uint32_t pc) {{")
        if regs: w("  V " + ", ".join(f"r{r}" for r in bits(regs)) + ";")
        if p.pic: w("  const uint32_t B = c.bias;")
        entries = [b for b in blocks if b in g.enterable]; others = [e for e in entries if e != f]; key = "(pc - B)" if p.pic else "pc"
        if others:
            w(f"  if ({key} != {h(f)}) [[unlikely]] switch ({key}) {{")
            for e in others: w(f"    case {h(e)}: goto E_{e:05x};")
            w("  }")
        else: w("  (void)pc;")
        flush = lambda m: " ".join(f"c.r[{r}] = r{r};" for r in bits(m))
        load = lambda m: " ".join(f"r{r} = c.r[{r}];" for r in bits(m))
        junk = lambda m: " ".join((f"c.r[{r}] = " if CLOBBERED >> r & 1 else "") + f"r{r} = poison();" for r in bits(m & regs)) + " " if POISON else "" # (a saved register's place in the context is left alone, as it is without --poison)
        resumed = {x for b in blocks if B[b][0] and B[b][0][-1].word & 0xc0000 and B[b][1] in ('cbi', 'icond') for x in B[b][2]} # after an interrupt
        conts = {B[b][3] for b in blocks if b in F.callee and F.known(b) is not None and b not in F.noreturn}
        def stub(e):
            if POISON and e != f and e not in resumed and (e in F.refused or e in conts and e not in F.outside): w(f"E_{e:05x}: spu_fatal(c, {g.addr(e)}, \"entered in the middle of a function\");"); return
            w(f"E_{e:05x}: {load(g.lv[e])} goto L_{e:05x};")
        w(f"  goto E_{f:05x};")
        for e in entries: stub(e)
        for b in blocks:
            ins, kind, s, cont = B[b]; m = g.dirty[b] | F.df[b]; pre = g.pre[b]; plain = set(); g.est = {}; g.facts = dict(know.get(b, {}))
            w(f"L_{b:05x}:;"); g.emit_body(ins if kind in ('fall', 'bad') else ins[:-1], plain, w)
            def jump(t):
                if t in own: return f"goto L_{t:05x};"
                fl = flush(m & (F.live.get(t, ALL) | 2))
                if t in g.owner: return f"{{ {fl} [[clang::musttail]] return f_{g.owner[t]:05x}(c, ls, {g.addr(t)}); }}"
                return f"{{ {flush(m)} return {g.addr(t)}; }}"
            if kind == 'bad': w(f"  {flush(m)} spu_fatal(c, {g.addr(ins[-1].pc + 4 if ins else b)}, \"undecodable instruction\");"); continue
            if kind == 'fall': w("  " + jump(s[0])); continue
            i = ins[-1]; pc = i.pc; inten = i.word & 0xc0000
            w(f"  // {pc:05x} {text(i)}")
            if g.polls(b, ins, s): w("  poll();")
            ret = flush(pre)
            if POISON and b in g.skip: ret = "".join(f"same(c, r{r}, c.r[{r}], {g.addr(pc)}, \"${r} not stored at a return\"); " for r in bits(g.skip[b])) + ret + junk(m & ~pre & ~g.skip[b] & ~F.returned(b))
            def leave(t):                                              # bi, iret
                if inten == 0x80000: w("    c.int_enabled = 0;")
                if inten == 0x40000: w(f"    c.int_enabled = 1; if (c.int_pending) [[unlikely]] return spu_interrupts_enabled(c, {t});")
            if kind == 'br': w("  " + jump(s[0]))
            elif kind == 'cond':
                v = f"w0(r{i.rt})" if i.name in ('brz', 'brnz') else f"h1(r{i.rt})"
                w(f"  if ({v} {'==' if i.name.endswith('hz') or i.name == 'brz' else '!='} 0) {jump(s[0])}"); w("  " + jump(s[1]))
            elif kind == 'halt':
                arg = f"r{i.ra}, " + (str(i.imm) if i.form == 'ri10' else f"r{i.rb}")
                w(f"  if ({i.name}({arg})) [[unlikely]] return spu_halt(c, {g.addr(pc)});"); w("  " + jump(s[0]))
            elif kind == 'cbi':
                if inten: w(f"  {{ {flush(m)}"); leave(g.addr(s[0])); w("  }")
                w("  " + jump(s[0]))
            elif kind == 'table':
                for x in g.switch(i, s): w(x if isinstance(x, str) else f"    case {h(x[1])}: {jump(x[0])}")
            elif kind == 'bi':
                w("  { uint32_t t = " + ("c.srr0" if i.name == 'iret' else f"w0(r{i.ra})") + f" & 0x3fffc; {ret}"); leave("t"); w("    return t; }")
            elif kind == 'icond':
                v = f"w0(r{i.rt})" if i.name in ('biz', 'binz') else f"h1(r{i.rt})"
                w(f"  if ({v} {'==' if i.name in ('biz', 'bihz') else '!='} 0) {{")
                if len(s) > 1:
                    if inten: w(f"    {flush(m)}"); leave(g.addr(s[1]))
                    w("    " + jump(s[1]))
                else: w(f"    uint32_t t = w0(r{i.ra}) & 0x3fffc; {ret}"); leave("t"); w("    return t;")
                w("  }"); w("  " + jump(s[0]))
            elif kind == 'stop':
                sig = i.imm if i.name == 'stop' else 0x3fff
                w(f"  {flush(pre)} {{ uint32_t n = spu_stop(c, {h(sig)}, {g.addr(pc)}, {g.addr(cont)}); if (n != {g.addr(cont)}) return n; }}")
                w(f"  {load(g.reload[b])} goto L_{cont:05x};" if cont in own and b not in F.noreturn else f"  return {g.addr(cont)};")
            elif kind == 'call':
                assert pc not in g.special_calls
                if i.name == 'bisled': g.unsupported(i); w(f"  {flush(m)} spu_fatal(c, {g.addr(pc)}, \"unhandled bisled\");"); continue
                t = F.callee.get(b); known = F.known(b); check = 0
                if i.name == 'bisl':
                    w(f"  {{ uint32_t t = w0(r{i.ra}) & 0x3fffc; r{i.rt} = pref({g.addr(cont)}); {flush(pre)}"); leave("t")
                    call = f"spu_call_indirect(c, ls, t, {g.addr(cont)})"
                else:
                    w(f"  {{ r{i.rt} = pref({g.addr(cont)}); {flush(pre)}"); t2 = target(i)
                    if t2 not in g.owner: call = f"spu_call_indirect(c, ls, {g.addr(t2)}, {g.addr(cont)})"
                    else: call = f"spu_call{'_flow' if known is not None else ''}(c, ls, &f_{g.owner[t2]:05x}, {g.addr(t2)}, {g.addr(cont)})"
                    if POISON and known is not None:
                        check = F.touched(known) & F.keeps[known] & (0 if b in F.noreturn else F.live.get(cont, ALL)); w("    " + junk(m & ~pre & ~g.keep[b]) + " ".join(f"const V s{r} = c.r[{r}];" for r in bits(check)))
                w(f"    uint32_t n = {call}; if (n != {g.addr(cont)}) [[unlikely]] return n;")
                if check: w("    " + " ".join(f"same(c, s{r}, c.r[{r}], {g.addr(pc)}, \"${r} changed over a call\");" for r in bits(check)))
                if b in F.noreturn or cont not in own: w(f"  }} return {g.addr(cont)};"); continue
                if POISON and known is not None: w("    " + junk(F.MOD[known] & ~F.live.get(cont, ALL)))
                w(f"  }} {load(g.reload[b])} goto L_{cont:05x};")
        w("}\n")

    # ---- float runs
    # An exact float instruction checks its result for the SPU's extended range and turns -0 into +0. Both can wait: in a run of instructions without
    # side effects the plain host operations are done first, and the numbers floatrun.py has picked are looked at once, at the end. If one is out of range, everything
    # that depends on the run's float results is computed again with the exact forms. -0 only has to go where something looks at the bits.
    BARRIER = {'rdch', 'rchcnt', 'wrch', 'sync', 'dsync', 'dfa', 'dfs', 'dfm', 'dfma', 'dfms', 'dfnms', 'dfnma', 'fesd', 'frds', 'fscrrd', 'fscrwr'}
    ANY_ZERO = FAST | set(COMPARE) | {'cflts', 'cfltu'}                # -0 and +0 are the same to these
    LONGEST = 40                                                       # float instructions in a run: their inputs stay live until the check
    def emit_body(g, body, plain, w):
        run, tainted, floats, length = [], set(), 0, 0
        def close():
            nonlocal run, tainted, floats, length
            if floats < 2:
                for i in run: g.emit_insn(i, plain, w); advance(g.facts, i, g.constant)
            elif run: g.emit_run(run, plain, w)
            run, tainted, floats, length = [], set(), 0, 0
        for i in body:
            u = set(uses(i)); load = i.name in ('lqd', 'lqx', 'lqa', 'lqr')
            if i.name in g.BARRIER or ((i.name in STORES or load) and u & tainted) or (i.name in FAST and length >= g.LONGEST): close()
            if i.name in g.BARRIER: g.emit_insn(i, plain, w); advance(g.facts, i, g.constant); continue
            run.append(i)
            if i.name in FAST or i.name in COMPARE: floats += 1; length += i.name in FAST; tainted |= set(defs(i))
            elif u & tainted: tainted |= set(defs(i))
            else: tainted -= set(defs(i))
        close()

    def constants(g, f):
        """What is known about the registers at the start of every block of function f, whatever way leads there: constants, masks, sizes of numbers (floatrun.py)."""
        blocks = g.funcs[f]; own = set(blocks); p, F = g.p, g.flow
        open_ = {f} | (g.an.taken | set(g.extra)) & own
        for b, (ins, kind, s, cont) in g.blocks.items():
            if kind in ('cbi', 'icond') and ins[-1].word & 0xc0000: open_ |= set(s) & own
            if F is None and cont is not None and cont in own and kind != 'halt': open_.add(cont)
        if p.name in GENERATED_CALLS: return {}
        into = {b: {} for b in open_}; work = list(open_)
        while work:
            b = work.pop(); st = dict(into[b]); ins, kind, s, cont = g.blocks[b]
            for i in ins: advance(st, i, g.constant)
            nxt = [x for x in s if x in own]
            if kind == 'call' and cont in own and F is not None:
                t = F.known(b)
                if t is None: st = {}
                else:
                    for q in [q for q in st if F.MOD[t] >> q & 1]: del st[q]
                nxt = [cont]
            elif kind == 'stop': st, nxt = {}, [cont] if cont in own else []
            elif kind == 'halt': nxt = [x for x in s if x in own]
            for x in nxt:
                if x in open_: continue
                old = into.get(x)
                if old is None: new = dict(st)
                else:
                    new = {}
                    for q, v in old.items():
                        y = st.get(q)
                        if y is None: continue
                        if y == v: new[q] = v
                        elif is_mask(y) and is_mask(v): new[q] = ('m',)
                        elif bound(y) is not None and bound(v) is not None: new[q] = ('b', max(bound(y), bound(v)))
                if new != old: into[x] = new; work.append(x)
        return into

    def emit_run(g, run, plain, w):
        plan = Plan(run, g.facts, g.constant); bars = min(3, max(1, (len(plan.checks) + 3) // 5))
        w("  { " + " ".join(f"__m128 over{k} = none();" for k in range(bars)) if plan.checks else "  {")
        looks = 0
        def look(v):
            nonlocal looks
            looks += 1; k = (looks - 1) % bars; return f"over{k} = look(over{k}, {v});"
        for kind, r in sorted(plan.checks):
            if kind == 'r': w(f"  hide(r{r}); {look(f'r{r}')}" if r in g.opaque else f"  {look(f'r{r}')}")
        cur, raw, taint, redo, n = {}, set(), {}, [], 0                # register -> its newest value; values that may be -0; values to compute again
        def name(r, any_zero, zero="nz"):
            v = cur.get(r, f"r{r}"); return v if any_zero or v not in raw else f"{zero}({v})"
        for k, i in enumerate(run):
            before = sum(g.unhandled.values()); e = g.expr(i, plain)
            assert sum(g.unhandled.values()) == before, i.name
            host = i.name in FAST or k in plan.fast
            if i.name in g.FLOAT:
                for r in sorted(set(uses(i)) & g.opaque): w(f"  hide({cur.get(r, f'r{r}')});")
            put = lambda s, names: re.sub(r"\br(\d+)\b", lambda m: names[int(m.group(1))], s)
            names = {r: name(r, i.name in g.ANY_ZERO) for r in uses(i)}; tail = f"  // {i.pc:05x} {text(i)}"
            if not e: w("  " + tail)
            elif not defs(i): w("  " + put(e, names) + tail)
            else:
                rhs = e.split(' = ', 1)[1]; t = f"t{n}"; n += 1; hit = host or any(cur.get(r) in taint for r in uses(i))
                see = " " + look(t) if ('t', k) in plan.checks else ""
                if host: w(f"  V {t} = {i.name}_x{put(rhs, names)[len(i.name):-1]};{see}{tail}")
                else: w(f"  V {t} = {put(rhs, names)}{see}{tail}")
                if i.name in FAST: raw.add(t)
                if hit: taint[t] = i.pc; redo.append(f"{t} = {put(rhs, {r: name(r, False, 'pz') for r in uses(i)})}")
                cur[defs(i)[0]] = t
            advance(g.facts, i, g.constant)
            for r in defs(i):
                plain.discard(r)
                if i.name in PLAIN_MASK: plain.add(r)
        last = sorted((r, v) for r, v in cur.items() if v in raw)      # the registers leave the run without -0
        if last: w("  V " + ", ".join(f"q{r} = nz({v})" for r, v in last) + ";")
        if plan.checks:
            w(f"  if (beyond<{plan.K}>({'both(' * (bars - 1) + 'over0' + ''.join(f', over{k})' for k in range(1, bars))})) [[unlikely]] {{ " + " ".join(redo) + " " + " ".join(f"q{r} = {v};" for r, v in last) + f"{g.count(run)} }}")
        if VERIFY:
            w("  else { " + " ".join(f"const V s_{t} = pz({t});" if t in raw else f"const V s_{t} = {t};" for t in taint) + " " + " ".join(redo) + " " + " ".join(f"verify(s_{t}, {t}, {h(pc)});" for t, pc in taint.items()) + " " + " ".join(f"verify(q{r}, {v}, {h(taint[v])});" for r, v in last) + " }" if plan.checks else
              "  { " + " ".join(f"const V s_{t} = pz({t});" if t in raw else f"const V s_{t} = {t};" for t in taint) + " " + " ".join(redo) + " " + " ".join(f"verify(s_{t}, {t}, {h(pc)});" for t, pc in taint.items()) + " }")
        w("  " + " ".join(f"r{r} = {f'q{r}' if v in raw else v};" for r, v in sorted(cur.items())) + " }")

    def count(g, run): return f' again("{g.p.name}", {h(run[0].pc)});' if COUNT else ""

    def insns(g, b):
        """Block instructions plus the effects of runtime-generated code it calls."""
        ins = g.blocks[b][0]
        for i in ins:
            yield i
            if i.pc in GENERATED_CALLS.get(g.p.name, ()):
                words, at = generated_words(g.p, GENERATED_CALLS[g.p.name][i.pc])
                for x, q in zip(words, at): yield decode(x, q)

    def emit_insn(g, i, plain, w):
        before = sum(g.unhandled.values())
        if i.name in g.FLOAT:
            for r in sorted(set(uses(i)) & g.opaque): w(f"  hide(r{r});")
        e = g.expr(i, plain)
        if sum(g.unhandled.values()) != before:
            e = f"spu_fatal(c, {g.addr(i.pc)}, \"unhandled instruction {i.name}\");"
        w(f"  {e or ''}  // {i.pc:05x} {text(i)}")
        for r in defs(i):
            plain.discard(r)
            if i.name in PLAIN_MASK: plain.add(r)

    def switch(g, i, targets):
        """A jump through a table: the targets are addresses, too far apart for the compiler to make a table of its own (it would search, up to seven compares for the interpreter of
        Havok's bounding volume code). So the address is turned into a number first. Lines, and (target, case) for the cases."""
        t = f"w0(r{i.ra}) & 0x3fffc"; bias = ' - B' if g.p.pic else ''; lo, hi = min(targets), max(targets); n = (hi - lo >> 2) + 1
        if len(targets) < 5 or n > 16384 or len(targets) > 254:
            yield f"  {{ uint32_t t = {t}; switch (t{bias}) {{"
            for x in targets: yield x, x
        else:
            at = [0] * n
            for k, x in enumerate(targets): at[x - lo >> 2] = k + 1
            yield f"  {{ static const uint8_t at[{n}] = {{{','.join(map(str, at))}}}; uint32_t t = {t}, k = (t{bias} - {h(lo)}) >> 2; switch (k < {n} ? at[k] : 0) {{"
            for k, x in enumerate(targets): yield x, k + 1
        yield '  } spu_fatal(c, t, "jump to an address that is not in its table"); }'

    def polls(g, b, ins, succs):
        """A short backward loop that only loads may be waiting for another agent to write local store."""
        for t in succs:
            if t <= ins[-1].pc and ins[-1].pc - t < 24 * 4:
                body = [g.an.insn.get(a) for a in range(t, ins[-1].pc + 4, 4)]
                if None in body: continue
                names = {i.name for i in body}
                if any(n[0:2] == 'lq' for n in names) and not names & (STORES | {'wrch', 'rdch', 'rchcnt'} | CALLS): return True
        return False

    def write(g, outdir):
        p, files, chunks, cur, count = g.p, [], [], [], 0
        for f in sorted(g.funcs):
            if count > INSNS_PER_FILE: chunks.append(cur); cur, count = [], 0
            at = len(cur); g.emit_function(f, cur)
            if p.name in SCALAR: scalarize(g, f, cur, at)
            for b, macro in NATIVE_AT.get((p.hash, f), {}).items():
                if b == 'calls': # every call out of this function through a macro
                    for k in range(at, len(cur)): cur[k] = re.sub(r"uint32_t n = (spu_call\w*\([^;]*, (0x[0-9a-f]+)\)); if", rf"uint32_t n = {macro}(\2, \1) if", cur[k])
                    continue
                mark = f"L_{b:05x}:;\n" if b else f"uint32_t f_{f:05x}(SpuContext& c, uint8_t* ls, uint32_t pc) {{\n"; k = next(k for k in range(at, len(cur)) if mark in cur[k] + "\n"); cur[k] = (cur[k] + "\n").replace(mark, mark[:-1] + " " + macro + "\n", 1)[:-1]
            if native := NATIVE.get((p.hash, f)):
                name, k = f"f_{f:05x}", next(k for k in range(at, len(cur)) if cur[k].startswith(f"uint32_t f_{f:05x}("))
                cur[k] = cur[k].replace(name, name + "_steps", 1)
                cur.append(f"uint32_t {name}(SpuContext& c, uint8_t* ls, uint32_t pc) {{ if (pc == {h(f)} && kz::native::{native}(c, ls)) return spu_word0(c.r[0]) & 0x3fffc; return {name}_steps(c, ls, pc); }}\n")
            count += sum(len(g.blocks[b][0]) for b in g.funcs[f])
        chunks.append(cur)
        head = "// Generated by port/tools/spurecomp. Do not edit.\n"
        with open(os.path.join(outdir, f"{p.name}.h"), 'w', newline='\n') as o:
            o.write(head + '#pragma once\n#include "kz/spu_ops.h"\n' + ('#include "kz/spu_native.h"\n' if any(x == p.hash for x, _ in (*NATIVE, *NATIVE_AT)) else '') + 'namespace kz::gen_' + p.name + " {\n")
            for f in sorted(g.funcs): o.write(f"uint32_t f_{f:05x}(SpuContext& c, uint8_t* ls, uint32_t pc);\n" + (f"uint32_t f_{f:05x}_steps(SpuContext& c, uint8_t* ls, uint32_t pc);\n" if (p.hash, f) in NATIVE else ""))
            o.write("}\n")
        for k, c in enumerate(chunks):
            fn = f"{p.name}_{k:02d}.cpp"; files.append(fn)
            with open(os.path.join(outdir, fn), 'w', newline='\n') as o:
                o.write(head + f'#include "{p.name}.h"\nnamespace kz::gen_{p.name} {{\nusing namespace kz::spu;\n\n')
                o.write("\n".join(c)); o.write("}\n")
        lo = min(g.enterable); hi = max(g.enterable) + 4
        idx = [1 + g.fn_ids[g.owner[a]] if a in g.enterable else 0 for a in range(lo, hi, 4)]
        fn = f"{p.name}_table.cpp"; files.append(fn)
        ga = p.img_off + 0x10000
        with open(os.path.join(outdir, fn), 'w', newline='\n') as o:
            o.write(head + f'#include "{p.name}.h"\nnamespace kz {{\nusing namespace gen_{p.name};\n')
            o.write(f"static const uint16_t kIndex[{len(idx)}] = {{\n")
            for k in range(0, len(idx), 32): o.write(",".join(map(str, idx[k:k + 32])) + ",\n")
            o.write("};\nstatic const SpuFn kFns[] = {\n")
            fs = sorted(g.funcs)
            for k in range(0, len(fs), 8): o.write(", ".join(f"f_{f:05x}" for f in fs[k:k + 8]) + ",\n")
            guid = ", ".join(f"0x{b:02x}" for b in (p.guid or b'\0' * 16))
            o.write(f"}};\nextern const SpuProgram kSpuProgram_{p.name} = {{\n    \"{p.name}\", {json.dumps(p.label)}, "
                    f"{h(ga)}, {h(p.base)}, {h(len(p.image))}, {h(p.mem_size)}, {h(p.entry)}, {int(p.pic)},\n"
                    f"    {{{guid}}},\n    {h(lo)}, {len(idx)}, kIndex, kFns}};\n}}  // namespace kz\n")
        return files

STEPS = False                                                          # --steps: estimate and interpolation as two steps, as the tests expect
FLOW = True                                                            # --no-flow: every register goes through the context at every call, as the tests expect
POISON = False                                                         # --poison: garbage in registers that regflow.py takes for dead, and checks of the saved ones
COUNT = False                                                          # --count: how often the runs are computed again, by address (KZ_SPU_COUNT)
VERIFY = False                                                         # --verify: also compute the exact forms and compare
def write_registry(outdir, names, files):
    with open(os.path.join(outdir, "registry.cpp"), 'w', newline='\n') as o:
        o.write('// Generated by port/tools/spurecomp. Do not edit.\n#include "kz/spu_context.h"\nnamespace kz {\n')
        for n in names: o.write(f"extern const SpuProgram kSpuProgram_{n};\n")
        o.write("extern const SpuProgram* const kSpuPrograms[] = {\n" + "".join(f"    &kSpuProgram_{n},\n" for n in names) +
                f"}};\nextern const uint32_t kSpuProgramCount = {len(names)};\n}}\n")
    with open(os.path.join(outdir, "CMakeLists.txt"), 'w', newline='\n') as o:
        o.write("# Generated by port/tools/spurecomp. Static library kz_spu; the runtime supplies the functions\n"
                "# marked RUNTIME in kz/spu_context.h.\ncmake_minimum_required(VERSION 3.20)\nproject(kz_spu CXX)\n"
                "set(CMAKE_CXX_STANDARD 20)\nadd_library(kz_spu STATIC\n  registry.cpp\n" +
                "".join(f"  {f}\n" for f in files) + ")\n"
                "target_include_directories(kz_spu PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../../runtime/include)\n"
                "# -frounding-math: the code runs with MXCSR set to truncate, FTZ and DAZ, so constants must not be\n"
                "# folded with the default rounding mode.\n"
                "target_compile_options(kz_spu PRIVATE /O2 /arch:AVX2 /EHs-c- /GR- /GS- -Wno-unused-label\n"
                "  /clang:-frounding-math /clang:-fdenormal-fp-math=preserve-sign /clang:-ffp-contract=off)\n")

# One program, in a worker of its own (--jobs N): the programs do not depend on each other, so each worker scans the EBOOT once and translates whole programs.
# The results come back in the order of the programs, so the output is the same as with one worker.
_progs = None
def _worker_init(eboot, flags):
    global _progs, FLOW, POISON, STEPS, VERIFY
    FLOW, POISON, STEPS, VERIFY = flags; _progs = {p.name: p for p in scan(eboot)}
def _one(job):
    name, outdir = job; return _translate(_progs[name], outdir)
def _translate(p, outdir):
    g = Gen(p)
    fs = g.write(outdir)
    an = g.an
    rep = dict(name=p.name, label=p.label, file_off=p.file_off, sha1=p.hash, base=p.base, pic=p.pic,
        image=len(p.image), instructions=len(an.insn), functions=len(g.funcs), enterable=len(g.enterable),
        jump_tables=len(an.jumps), const_loads=g.const_loads, unhandled=dict(g.unhandled),
        bad={hex(a): r for a, r in an.bad.items()}, unresolved=[hex(a) for a in an.unresolved],
        channels={f"{n} {c}": k for (n, c), k in sorted(an.channels.items())},
        mfc={('?' if k is None else hex(k)): v for k, v in an.mfc.items()}, files=fs,
        opcodes=dict(collections.Counter(i.name for i in an.insn.values())))
    return p.name, fs, rep, f"{p.name:9} insns {len(an.insn):6} functions {len(g.funcs):5} unhandled {dict(g.unhandled)}"

def main():
    global VERIFY, STEPS, FLOW, POISON
    if '--no-flow' in sys.argv: FLOW = False; sys.argv.remove('--no-flow')
    if '--poison' in sys.argv: POISON = True; sys.argv.remove('--poison')
    if '--steps' in sys.argv: STEPS = True; sys.argv.remove('--steps')
    if '--verify' in sys.argv: VERIFY = True; sys.argv.remove('--verify')
    if '--count' in sys.argv: COUNT = True; sys.argv.remove('--count')
    jobs = 1
    if '--jobs' in sys.argv: i = sys.argv.index('--jobs'); jobs = max(1, int(sys.argv[i + 1])); del sys.argv[i:i + 2]
    eboot, outdir, want = sys.argv[1], sys.argv[2], set(sys.argv[3:])
    os.makedirs(outdir, exist_ok=True)
    t0 = time.time()
    progs = [p for p in scan(eboot) if not want or p.name in want]
    jobs = min(jobs, len(progs))
    if jobs > 1:
        import multiprocessing
        order = sorted(progs, key=lambda p: -len(p.image))          # the largest first, so that no worker is left with one at the end
        with multiprocessing.Pool(jobs, _worker_init, (eboot, (FLOW, POISON, STEPS, VERIFY))) as pool:
            done = dict(zip([p.name for p in order], pool.map(_one, [(p.name, outdir) for p in order], chunksize=1)))
        results = [done[p.name] for p in progs]
    else:
        results = [_translate(p, outdir) for p in progs]
    names, files, report = [], [], []
    for name, fs, rep, line in results:
        names.append(name); files += fs; report.append(rep); print(line, flush=True)
    write_registry(outdir, names, files)
    json.dump(report, open(os.path.join(outdir, "report.json"), 'w'), indent=1)
    print(f"{len(progs)} programs, {sum(r['instructions'] for r in report)} instructions, {jobs} at once, {time.time() - t0:.1f}s")

if __name__ == '__main__':
    main()
