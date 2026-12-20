#!/usr/bin/env python3
"""match_data.py OLD.elf NEW.elf ADDR:kind ...: data addresses that match.py cannot find through a nearby TOC slot.
  global  code reaches it as base + offset from a TOC slot up to 0x40000 below; every such reference votes for base' + offset
  table   a table of function descriptors (a class's): its entries' functions are found in NEW, then the table holding them
  bytes   read-only bytes (a string, a constant table): the same 32 bytes in NEW, exactly once
  entry   a table entry pointing at a string: the entry in NEW pointing at the same string (found as bytes)"""
import collections, struct, sys
sys.argv, args = sys.argv[:3], sys.argv[3:]
exec(open(__file__.replace('match_data.py', 'match.py')).read().replace('\nmain()\n', '\n'))
old, new = Elf(sys.argv[1]), Elf(sys.argv[2]); idx = {n: Index(new, n) for n in (32, 24, 16, 12, 8)}

def slots(e):            # every lwz rX,d(r2) in the code: (word index, slot address)
    for i, w in enumerate(e.words):
        if w >> 26 == 32 and (w >> 16) & 31 == 2:
            d = w & 0xFFFF; d -= 0x10000 if d & 0x8000 else 0; yield i, e.toc + d
old_slots = list(slots(old))

def global_(a, window=0x40000):
    votes = collections.Counter(); seen_slots = {}
    for i, s in old_slots:
        v = old.u32(s)
        if v is None or not (v <= a < v + window): continue
        na, _ = map_code(old, new, idx, old.text_va + i * 4)
        if na is None: continue
        nw = new.word(na)
        if nw is None or nw >> 26 != 32 or (nw >> 16) & 31 != 2: continue
        nd = nw & 0xFFFF; nd -= 0x10000 if nd & 0x8000 else 0; nv = new.u32(new.toc + nd)
        if nv is not None: votes[nv + (a - v)] += 1
    return votes

def descriptors(e):      # {code address: [descriptor addresses]} for {code, toc} pairs in the data
    out = collections.defaultdict(list); va, off, fsz, _ = e.segs[1]; d = e.d[off:off + fsz]
    for k in range(0, len(d) - 8, 4):
        c, t = struct.unpack_from('>II', d, k)
        if t == e.toc and e.text_va <= c < e.text_va + len(e.words) * 4: out[c].append(va + k)
    return out
_desc = {}
def table(a, n=8):
    if 'o' not in _desc: _desc['o'], _desc['n'] = descriptors(old), descriptors(new); _desc['o_rev'] = {d: c for c, ds in _desc['o'].items() for d in ds}
    want = []
    for k in range(n):                      # the table's first entries: descriptors -> code -> new code -> new descriptors
        d = old.u32(a + 4 * k); c = _desc['o_rev'].get(d)
        if c is None: want.append(None); continue
        nc, _ = map_code(old, new, idx, c); want.append(set(_desc['n'].get(nc, [])) if nc else None)
    va, off, fsz, _ = new.segs[1]; data = new.d[off:off + fsz]; hits = []
    for k in range(0, len(data) - 4 * n, 4):
        ok = all(w is None or struct.unpack_from('>I', data, k + 4 * j)[0] in w for j, w in enumerate(want))
        if ok and sum(w is not None for w in want) >= 3: hits.append(va + k)
    return hits

def bytes_(a, n=32):
    o = old.off(a); pat = old.d[o:o + n]; hits = []; p = new.d.find(pat)
    while p >= 0: hits.append(p); p = new.d.find(pat, p + 1)
    res = []
    for p in hits:
        for va, off, fsz, _ in new.segs:
            if off <= p < off + fsz: res.append(va + p - off)
    return res

def entry(a):            # a 4-byte pointer to a string: find the string, then the pointer to it
    s = old.u32(a); ns = bytes_(s, 16); out = []
    for t in ns:
        pat = struct.pack('>I', t); p = new.d.find(pat)
        while p >= 0:
            for va, off, fsz, _ in new.segs:
                if off <= p < off + fsz and (p - off) % 4 == 0: out.append(va + p - off)
            p = new.d.find(pat, p + 1)
    return out

for arg in args:
    a, _, kind = arg.partition(':'); a = int(a, 16)
    if kind == 'global':
        v = global_(a); print('%08X global: %s' % (a, ', '.join('%08X x%d' % x for x in v.most_common(3)) or 'nothing'), flush=True)
    elif kind == 'table':
        h = table(a); print('%08X table: %s' % (a, ' '.join('%08X' % x for x in h[:5]) or 'nothing'), flush=True)
    elif kind == 'bytes':
        h = bytes_(a); print('%08X bytes: %s' % (a, ' '.join('%08X' % x for x in h[:5]) or 'nothing'), flush=True)
    elif kind == 'entry':
        h = entry(a); print('%08X entry: %s' % (a, ' '.join('%08X' % x for x in h[:5]) or 'nothing'), flush=True)
