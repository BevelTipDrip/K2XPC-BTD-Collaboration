"""frametree.py NAME [LEAST_MS] [DEEPEST]: what an ordinary frame of the main thread is made of on the Deck: a tree of the game's own calls, ms of processor time a frame, without the ticks of the logic. From samples every 0.2 ms
(test/ticks-linux, KZ_TICK_WHOLE=1; <captures>/stacks/NAME-ticks.txt), on the way itself (NAME.json); each counts for the processor time the thread has had since the one before, so waiting counts nothing.  From kb/. Made 2027-01-01."""
import bisect, collections, glob, json, re, sys
import numpy as np
n = sys.argv[1]; least = float(sys.argv[2]) if len(sys.argv) > 2 else .15; deepest = int(sys.argv[3]) if len(sys.argv) > 3 else 30
A = []
for p in glob.glob('../K2XPC-BTD-Collaboration/generated/ppu/ppu_*.cpp'): A += [int(m[1], 16) for m in re.finditer(r'^PPU_FUNC\((?:sub|orig)_([0-9A-F]{8})\)', open(p, errors='ignore').read(), re.M)]
A = sorted(set(A)); fn = lambda x: A[max(bisect.bisect_right(A, x) - 1, 0)]; cache = {}
f = open('../captures/stacks/%s-ticks.txt' % n); base = int(f.readline().split()[1], 16); z = json.load(open('../captures/deck/%s.json' % n))['stretches'][0]; was = None; tree = collections.Counter(); anyw = collections.Counter(); tot = [0., 0.]; host = 0.; flips = None; N = 0; short = 0.
for l in f:
    w = l.split(None, 4)
    if len(w) < 4: continue
    at, cpu, tick = int(w[0]), int(w[1]), w[2] == '1'; d = 0 if was is None else min(max(cpu - was, 0), 1000000) / 1e6; was = cpu
    if not z['from'] < at < z['to']: continue
    N += 1; tot[tick] += d
    if tick or not d: continue
    k = w[4].strip() if len(w) > 4 else ''; p = cache.get(k)
    if p is None:
        p = []
        for a in [fn(int(x, 16)) for x in k.split()][::-1]:
            if not p or p[-1] != a: p.append(a)
        cache[k] = p = tuple(p)
    if not base <= int(w[3], 16) < base + 0x8000000: host += d
    for q in range(1, len(p) + 1): tree[p[:q]] += d
    for a in set(p): anyw[a] += d
sys.path.insert(0, 'tools'); import k2xjobs as J
names, E = J.load('../captures/deck/%s.waits' % n); F = ((E['kind'] == J.KIND['FLIP']) & (E['t0'] > z['from']) & (E['t0'] < z['to'])).sum()
print('%s: %d samples on the way, %d frames; processor time a frame: %.2f ms, and %.2f in ticks; in the port or the system %.2f' % (n, N, F, tot[0] / F, tot[1] / F, host / F))
def show(p, d):
    for x in sorted((x for x in tree if len(x) == len(p) + 1 and x[:len(p)] == p), key=lambda x: -tree[x]):
        if tree[x] / F < least or d > deepest: continue
        q = x                                                     # a chain of calls that only hand on is one line
        while True:
            c = [y for y in tree if len(y) == len(q) + 1 and y[:len(q)] == q and tree[y] > .93 * tree[q]]
            if not c: break
            q = c[0]
        print('%s%s %.2f' % ('  ' * d, ' > '.join('%06X' % a for a in q[len(p):][:1] + q[len(p):][1:][-2:]), tree[q] / F)); show(q, d + 1)
show((), 0); print('by function anywhere:', ', '.join('%06X %.2f' % (a, v / F) for a, v in anyw.most_common(60)))
