"""Lists the MFC commands and stop codes each program uses: constants that reach channel 21 within a function."""
import collections, sys
from spurecomp import *

def reaching(g, pred, b, k, r, depth=0, seen=None):
    """Constants register r can hold before instruction k of block b; None stands for anything else."""
    seen = set() if seen is None else seen
    ins = g.blocks[b][0]
    while k > 0:
        k -= 1; i = ins[k]
        if r not in defs(i): continue
        rec = lambda q: reaching(g, pred, b, k, q, depth + 1, seen)
        if i.name in ('il', 'ila'): return {i.imm}
        if depth > 6: return {None}
        if i.name in ('ori', 'shlqbyi', 'rotqbyi') and i.imm == 0: return rec(i.ra)
        if i.name in ('ori', 'ai'): return {v if v is None else v | i.imm if i.name == 'ori' else v + i.imm for v in rec(i.ra)}
        if i.name == 'selb': return rec(i.ra) | rec(i.rb)
        return {None}
    if (b, r) in seen: return set()
    seen.add((b, r))
    if not pred[b]: return {None}
    out = set()
    for q, after_call in pred[b]:
        if after_call and r < 80 and r != 1: out.add(None)
        else: out |= reaching(g, pred, q, len(g.blocks[q][0]), r, depth, seen)
    return out

def main():
    per, unk, stops = collections.defaultdict(collections.Counter), collections.Counter(), collections.defaultdict(set)
    for p in scan(sys.argv[1]):
        g = Gen(p)
        pred = collections.defaultdict(list)
        for a, (_, kind, s, cont) in g.blocks.items():
            for x in s: pred[x].append((a, False))
            if cont is not None and kind != 'halt': pred[cont].append((a, True))
        for b, (ins, *_ ) in g.blocks.items():
            for k, i in enumerate(ins):
                if i.name == 'stop': stops[p.name].add(i.imm)
                if i.name == 'wrch' and i.ra == 21:
                    for v in reaching(g, pred, b, k, i.rt):
                        if v is None: unk[p.name] += 1
                        else:
                            per[v & 0xffff][p.name] += 1
                            if v & 0xff in (1,): print("odd command", hex(v), p.name, hex(i.pc))
    for c in sorted(per): print(hex(c), sum(per[c].values()), dict(per[c]))
    print('computed or passed as argument:', dict(unk))
    print('stop codes:', {k: sorted(map(hex, v)) for k, v in stops.items()})

main()
