"""Checks the control flow of the recompiled game against an independent reading of the executable.

usage: check_flow.py <eboot.elf> <generated dir> <words.txt>
1. Every emitted jump table must hold exactly the entries allowed by the bound check in the original code (cmplwi index, n).
2. A separate walk from the function descriptors must reach exactly the instructions the recompiler translated.
"""
import collections
import glob
import re
import struct
import sys

d = open(sys.argv[1], 'rb').read()
q = lambda f, o: struct.unpack_from('>' + f, d, o)
phoff, shoff = q('QQ', 32)
segs = [q('IIQQQQ', phoff + 56 * i) for i in range(q('H', 56)[0])]
secs = [q('IIQQQQ', shoff + 64 * i) for i in range(q('H', 60)[0])]
off = lambda va: next(s[2] + va - s[3] for s in segs if s[0] == 1 and s[3] <= va < s[3] + s[5])
code = [(s[3], s[3] + s[5]) for s in secs if s[1] == 1 and s[2] & 4]
lo, hi = min(c[0] for c in code), max(c[1] for c in code) & ~3
T = struct.unpack('>%dI' % ((hi - lo) // 4), d[off(lo):off(lo) + hi - lo])
W = lambda a: T[(a - lo) >> 2]
sx = lambda v, b: (v & (1 << b) - 1) - (v >> (b - 1) & 1) * (1 << b)
isb = lambda w: w >> 26 in (16, 18)
target = lambda a, w: (0 if w & 2 else a) + (sx(w & 0x3FFFFFC, 26) if w >> 26 == 18 else sx(w & 0xFFFC, 16))
isr = lambda w: w & 0xFC0007FE in (0x4C000020, 0x4C000420)       # bclr, bcctr
leaves = lambda w: not w & 1 and (w >> 26 == 18 or (w >> 26 == 16 or isr(w)) and w >> 21 & 20 == 20)

emitted = {}
for f in glob.glob(sys.argv[2] + '/ppu_*.cpp'):
    for m in re.finditer(r'switch \(\(u32\)ctx\.ctr\) \{(.*)default: kz_bad_jump\(ctx, 0x(\w+)', open(f).read()):
        emitted[int(m[2], 16)] = {int(x, 16) for x in re.findall(r'case 0x(\w+):', m[1])}

into = collections.defaultdict(list)
for a in range(lo, hi, 4):
    if isb(W(a)) and not W(a) & 1:
        into[target(a, W(a))].append(a)


def bound(a):
    """number of entries of the table behind the bctr at a"""
    todo, seen = [a - 4], set()
    while todo:
        b = todo.pop(0)
        for _ in range(60):
            if b in seen:
                break
            seen.add(b)
            w = W(b)
            if w >> 26 == 10 and not w >> 21 & 1:
                return (w & 0xFFFF) + 1
            todo += [x for x in into[b] if x not in seen]
            if leaves(W(b - 4)):
                break
            b -= 4
    return None


bad, tables = 0, {}
for a in range(lo, hi, 4):
    if W(a) == 0x4E800420:
        n = bound(a)
        tables[a] = {a + 4 + sx(W(a + 4 + 4 * k), 32) & 0xFFFFFFFF for k in range(n)} if n else None
for a, t in sorted(emitted.items()):
    if tables.get(a) != t:
        bad += 1
        print(f'table behind {a:X}: emitted {len(t)} targets, the code allows {len(tables[a]) if tables.get(a) else "an unknown number"}')

entry = q('Q', 24)[0]
toc = q('I', off(entry) + 4)[0]
opd = next(s for s in secs if s[1] == 1 and s[3] <= entry < s[3] + s[5])
work = [c for c, t in (q('II', opd[4] + 8 * i) for i in range(opd[5] // 8)) if t == toc and lo <= c < hi]
imports = {int(x, 16) for x in re.findall(r'sub_(\w+)\) \{ st64\([^\n]*kz_import', ''.join(open(f).read() for f in glob.glob(sys.argv[2] + '/ppu_*.cpp')))}
seen = set()
while work:
    a = work.pop()
    while lo <= a < hi and a not in seen and a not in imports:
        seen.add(a)
        w = W(a)
        if isb(w):
            work.append(target(a, w))
        work += emitted.get(a, ())
        if leaves(w):
            break
        a += 4
want, got = collections.Counter(W(a) for a in seen), {}
for line in open(sys.argv[3]):
    w, n, _ = line.split()
    got[int(w, 16)] = int(n)
if got != dict(want):
    bad += 1
    print(f'instructions: recompiler {sum(got.values())}, independent walk {len(seen)}')
print(f'{len(emitted)} jump tables, {len(seen)} instructions, {len(imports)} import stubs, {bad} problems')
sys.exit(bad != 0)
