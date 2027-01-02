"""ticktree.py NAME [LEAST_MS] [FROM_S TO_S]: what a tick of the game's logic (sub_00253FB8, 15 a second) is made of, from samples every 0.15 ms inside the ticks (test/ticks-linux, KZ_TICK_STACKS; <captures>/stacks/NAME-ticks.txt).
A tree from the tick down (and from 67B760, where the coroutines begin that it runs), ms a tick with all that a function calls; then the functions by what they take anywhere in the tree, for ordinary and for long ticks.  From kb/. Made 2027-01-01."""
import bisect, collections, glob, os, re, sys
import numpy as np
n = sys.argv[1]; least = float(sys.argv[2]) if len(sys.argv) > 2 else .25; f = '../captures/stacks/%s-ticks.txt' % n
A = []
for p in glob.glob('../K2XPC-BTD-Collaboration/generated/ppu/ppu_*.cpp'): A += [int(m[1], 16) for m in re.finditer(r'^PPU_FUNC\((?:sub|orig)_([0-9A-F]{8})\)', open(p, errors='ignore').read(), re.M)]
A = sorted(set(A)); fn = lambda x: A[max(bisect.bisect_right(A, x) - 1, 0)]
T = np.array([[int(x) for x in l.split()] for l in open(f + '.ticks')], dtype=np.int64); L = open(f).read().split('\n'); base = int(L[0].split()[1], 16); L = [l for l in L[1:] if l]; when = np.fromfile(f + '.when', '<u8').astype(np.int64)
if len(sys.argv) > 4: a, b = T[0, 0] + int(float(sys.argv[3]) * 1e9), T[0, 0] + int(float(sys.argv[4]) * 1e9); T = T[(T[:, 0] >= a) & (T[:, 0] < b)]
took = T[:, 1] / 1e6; print('%s: %d ticks over %.0f s, middle %.2f ms, mean %.2f, 95 %% %.2f, longest %.2f; %d samples' % (n, len(T), (T[-1, 0] - T[0, 0]) / 1e9, np.median(took), took.mean(), np.percentile(took, 95), took.max(), len(L)))
i = np.searchsorted(T[:, 0], when, 'right') - 1; ok = (i >= 0) & (when < T[np.maximum(i, 0), 0] + T[np.maximum(i, 0), 1] + 200000); ROOT = 0x253FB8; cache = {}
def path(l):
    w = l.split(); k = w[2:]; key = ' '.join(k); r = cache.get(key)
    if r is None:
        q = [fn(int(x, 16)) for x in k][::-1]; j = max((x for x, a in enumerate(q) if a == ROOT), default=-1); r = []
        for a in q[j:] if j >= 0 else q:                          # the tick runs the soldiers and others as coroutines with stacks of their own: those chains begin at 67B760
            if not r or r[-1] != a: r.append(a)
        cache[key] = r = tuple(r)
    return r, int(w[1], 16)
per = np.bincount(i[ok], minlength=len(T)); scale = np.where(per > 0, took / np.maximum(per, 1), 0)      # ms a sample stands for
tree = collections.Counter(); anyw = {0: collections.Counter(), 1: collections.Counter()}; host = 0.; total = 0.; lost = 0.; cut = np.percentile(took, 90); long_ = took >= cut
for x in np.flatnonzero(ok):
    p, rip = path(L[x]); ms = scale[i[x]]; total += ms
    if not (base <= rip < base + 0x8000000): host += ms
    if not p: lost += ms; continue
    for q in range(1, len(p) + 1): tree[p[:q]] += ms
    for a in set(p): anyw[int(long_[i[x]])][a] += ms
N = len(T); print('outside the game\'s code (the port, the system): %.2f ms a tick; without the tick in the chain: %.2f' % (host / N, lost / N))
def show(p, d):
    for x in sorted((x for x in tree if len(x) == len(p) + 1 and x[:len(p)] == p), key=lambda x: -tree[x]):
        if tree[x] / N >= least: print('%s%06X %.2f' % ('  ' * d, x[-1], tree[x] / N)); show(x, d + 1)
show((), 0)
print('by function anywhere, ms a tick: ordinary (%d) | the longest tenth (%d, from %.1f ms)' % ((~long_).sum(), long_.sum(), cut))
for a in sorted(anyw[1], key=lambda a: -(anyw[1][a] / max(1, long_.sum()) - anyw[0][a] / max(1, (~long_).sum())))[:24]: print('   %06X %6.2f | %6.2f' % (a, anyw[0][a] / max(1, (~long_).sum()), anyw[1][a] / max(1, long_.sum())))
