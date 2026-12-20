#!/usr/bin/env python3
"""Finds the addresses the port uses in one EBOOT (the disc's, 1.01) again in another (update 1.29).

  match.py OLD.elf NEW.elf ADDR[:kind] ...        kind: code (default) or data

Code: the instructions at ADDR, with what moves between versions masked (branch displacements, offsets into the TOC, the
immediates of lis), are looked for in NEW; a window that occurs exactly once wins. Windows of 32 down to 8 words are tried,
starting at ADDR and up to 32 words before or after it.
Data: every instruction of OLD that reaches ADDR through a TOC slot (lwz rX,d(r2): the slot holds ADDR or an address up to
0x1000 below it) is found in NEW as code; the slot it reads there gives the new address. The answers must agree.
Prints one line per address: old, new, how it was found. Read only.
"""
import collections, struct, sys


class Elf:
    def __init__(s, path):
        s.d = open(path, 'rb').read(); d = s.d
        ph, n = struct.unpack('>Q', d[32:40])[0], struct.unpack('>H', d[56:58])[0]
        s.segs = []
        for i in range(n):
            t, fl, off, va, pa, fsz, msz, al = struct.unpack('>IIQQQQQQ', d[ph + i * 56:ph + i * 56 + 56])
            if t == 1 and msz:
                s.segs.append((va, off, fsz, msz))
        tva, toff, tfsz, _ = s.segs[0]
        s.text_va = tva; s.words = list(struct.unpack('>%dI' % (tfsz // 4), d[toff:toff + tfsz - tfsz % 4]))
        entry = struct.unpack('>Q', d[24:32])[0]
        s.toc = s.u32(entry + 4)                       # the entry is a descriptor: {code, TOC}
        s.masked = [mask(w) for w in s.words]

    def off(s, a):
        for va, off, fsz, msz in s.segs:
            if va <= a < va + fsz:
                return off + a - va
        return None

    def u32(s, a):
        o = s.off(a); return struct.unpack('>I', s.d[o:o + 4])[0] if o is not None else None

    def word(s, a):
        i = (a - s.text_va) // 4; return s.words[i] if 0 <= i < len(s.words) else None


def mask(w):
    op = w >> 26
    if op == 18: return w & 0xFC000003                 # b: the target moves
    if op == 16: return w & 0xFFFF0003                 # bc
    ra = (w >> 16) & 31
    if op in (14, 15) and ra == 0 and op == 15: return w & 0xFFFF0000   # lis rX,hi
    if ra == 2 and op in (14, 32, 34, 36, 38, 40, 42, 44, 48, 50, 52, 54, 58, 62):
        return w & 0xFFFF0000 if op != 58 and op != 62 else w & 0xFFFF0003   # through the TOC
    return w


class Index:
    def __init__(s, e, n):
        s.n = n; s.at = collections.defaultdict(list); m = e.masked
        for i in range(len(m) - n):
            s.at[hash(tuple(m[i:i + n]))].append(i)

    def find(s, e, m):
        return [i for i in s.at.get(hash(tuple(m)), []) if e.masked[i:i + s.n] == m]


def similarity(old, new, a, b, n=64):
    """The share of the n masked words from a (old) and b (new) that are equal."""
    i, j = (a - old.text_va) // 4, (b - new.text_va) // 4
    if i < 0 or j < 0 or i + n > len(old.masked) or j + n > len(new.masked): return 0.0
    return sum(old.masked[i + k] == new.masked[j + k] for k in range(n)) / n


def map_code(old, new, idx, a):
    """Windows from a onwards only (code before a may have changed size); the candidate must look like a over 64 words."""
    i = (a - old.text_va) // 4; seen = {}
    for n in (32, 24, 16, 12, 8):
        for d in range(0, 33):
            j = i + d
            if j + n > len(old.masked): continue
            hits = idx[n].find(new, old.masked[j:j + n])
            if len(hits) == 1:
                c = new.text_va + (hits[0] - d) * 4
                if c not in seen: seen[c] = (similarity(old, new, a, c), n, d)
    if not seen: return None, 'code: CHANGED (no unique match from it onwards)'
    c, (sim, n, d) = max(seen.items(), key=lambda x: x[1][0])
    if sim < 0.6: return None, 'code: CHANGED (best %08X, %.0f%% alike)' % (c, 100 * sim)
    return c, 'code, %d words at +%d, %.0f%% alike over 64 words' % (n, d, 100 * sim)


def map_data(old, new, idx, a):
    votes = collections.Counter()
    for i, w in enumerate(old.words):
        if w >> 26 != 32 or (w >> 16) & 31 != 2: continue               # lwz rX, d(r2): the PS3's pointers are 32 bits
        disp = w & 0xFFFF; disp -= 0x10000 if disp & 0x8000 else 0
        v = old.u32(old.toc + disp)
        if v is None or not (v <= a < v + 0x1000): continue
        at = old.text_va + i * 4
        na, how = map_code(old, new, idx, at)
        if na is None: continue
        nw = new.word(na)
        if nw is None or nw >> 26 != 32 or (nw >> 16) & 31 != 2: continue
        nd = nw & 0xFFFF; nd -= 0x10000 if nd & 0x8000 else 0
        nv = new.u32(new.toc + nd)
        if nv is not None: votes[nv + (a - v)] += 1
    if not votes: return None, 'data: no reference through the TOC'
    best, n = votes.most_common(1)[0]
    return best, 'data, %d of %d references agree' % (n, sum(votes.values()))


def main():
    old, new = Elf(sys.argv[1]), Elf(sys.argv[2])
    idx = {n: Index(new, n) for n in (32, 24, 16, 12, 8)}
    for arg in sys.argv[3:]:
        a, _, kind = arg.partition(':'); a = int(a, 16)
        na, how = (map_data if kind == 'data' else map_code)(old, new, idx, a)
        print('%08X -> %s  %s' % (a, '%08X' % na if na is not None else '????????', how), flush=True)


main()
