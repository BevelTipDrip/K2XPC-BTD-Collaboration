"""memory.py NAME [HOW_MANY]: the main thread's memory accesses on the Deck (memmain.sh), inside the ticks of the game's logic and outside them: where the data came from, which functions and which single instructions wait, and for what
kind of address. Needs NAME.mem.gz, NAME.waits (the ticks) and NAME.log (where the game's memory lies).  From kb/. Made 2027-01-01.
The processor marks one instruction every so many clocks. For a load it says how long the data took; what share of a thread's time that is cannot be read from it directly (it works on meanwhile), so 'wait' is the sum of these times
over the samples' clocks: good for comparing places with each other, not as milliseconds."""
import collections, gzip, pickle, os, re, sys
import numpy as np
sys.path.insert(0, 'tools'); import k2xjobs as J
n = sys.argv[1]; most = int(sys.argv[2]) if len(sys.argv) > 2 else 24; D = '../captures/deck/'
g = int(re.search(r'guest memory at (?:0x)?([0-9A-Fa-f]+)', open(D + n + '.log', errors='replace').read())[1], 16)
names, E = J.load(D + n + '.waits'); k = E['kind'] == J.KIND['TICK']; o = np.argsort(E['t0'][k]); ta, tb = E['t0'][k][o].astype(np.int64), E['t1'][k][o].astype(np.int64)
rows = D + n + '.mem.pkl'
if not os.path.exists(rows):
    T, IP, AD, LV, WT, FN, OF, OP = [], [], [], [], [], [], [], []; W = re.compile(r'^\s*(\d+)\.(\d+):\s+([0-9a-f]+)\s+[0-9a-f]+ \|OP ([^|]*)\|LVL ([^|]*)\|[^|]*\|TLB ([^|]*)\|[^|]*\|\S*\s*\S*\s+(\d+)\s+([0-9a-f]+)\s*(.*)$'); kinds, ops = {}, {}; bad = 0
    for l in gzip.open(D + n + '.mem.gz', 'rt', errors='replace'):
        m = W.match(l)
        if not m: bad += 1; continue
        f = re.match(r'(?:sub|orig)_([0-9A-F]{8}).*\+0x([0-9a-f]+)', m[9]); T.append(int(m[1]) * 10**9 + int(m[2]) * 1000); AD.append(int(m[3], 16)); OP.append(ops.setdefault(m[4].strip(), len(ops))); LV.append(kinds.setdefault(m[5].strip(), len(kinds))); WT.append(int(m[7])); IP.append(int(m[8], 16)); FN.append(int(f[1], 16) if f else 0); OF.append(int(f[2], 16) if f else 0)
    pickle.dump((np.array(T), np.array(IP, np.uint64), np.array(AD, np.uint64), np.array(LV), np.array(WT), np.array(FN), np.array(OF), np.array(OP), kinds, ops, bad), open(rows, 'wb'))
T, IP, AD, LV, WT, FN, OF, OP, kinds, ops, bad = pickle.load(open(rows, 'rb')); i = np.searchsorted(ta, T, 'right') - 1; tick = (i >= 0) & (T < tb[np.maximum(i, 0)])
print('%s: %d samples over %.0f s (%d lines not read), %d of them in %d ticks' % (n, len(T), (T[-1] - T[0]) / 1e9, bad, tick.sum(), len(np.unique(i[tick])))); inv = {v: k for k, v in kinds.items()}; load = OP == ops.get('LOAD', -1)
far = np.isin(LV, [v for k, v in kinds.items() if 'RAM' in k]); near = np.isin(LV, [v for k, v in kinds.items() if 'L3' in k or 'L2' in k or 'Any cache' in k or 'Remote' in k])
for t, m in (('in the ticks', tick), ('outside', ~tick)):
    c = collections.Counter(LV[m & load].tolist()); q = m & load; print('%-12s loads %4.1f %% of the samples; from: %s' % (t, 100 * load[m].mean(), ', '.join('%s %.1f %% (%.0f clocks)' % (inv[k], 100 * v / q.sum(), WT[q & (LV == k)].mean()) for k, v in c.most_common(7)))); print('             wait for memory %.0f clocks a sample, for the caches behind the first %.0f' % (WT[m & far].sum() / m.sum(), WT[m & near].sum() / m.sum()))
m = tick & (WT > 0); tot = WT[m].sum(); print('\nfunctions in the ticks: share of the waiting, of it memory; share of the samples')
F = collections.Counter(); [F.update({a: b}) for a, b in zip(FN[m].tolist(), WT[m].tolist())]; G = collections.Counter(FN[tick].tolist()); H = collections.Counter(); [H.update({a: b}) for a, b in zip(FN[m & far].tolist(), WT[m & far].tolist())]; run = 0
for a, v in F.most_common(most): run += v; print('   %06X %5.1f %% (memory %4.1f %%)  %4.1f %%   together %3.0f %%' % (a, 100 * v / tot, 100 * H[a] / tot, 100 * G[a] / tick.sum(), 100 * run / tot))
print('%d functions wait at all; half of the waiting is in %d, 80 %% in %d' % (len(F), *(int(np.searchsorted(np.cumsum(sorted(F.values(), reverse=True)) / tot, x)) + 1 for x in (.5, .8))))
P = collections.Counter(); [P.update({(a, c): b}) for a, c, b in zip(FN[m].tolist(), OF[m].tolist(), WT[m].tolist())]; C = collections.Counter(zip(FN[m].tolist(), OF[m].tolist())); run = 0; print('\nsingle instructions: share of the waiting, times seen, mean clocks')
for a, v in P.most_common(most): run += v; print('   %06X+%-5X %5.2f %%  %4d  %4.0f   together %3.0f %%' % (*a, 100 * v / tot, C[a], v / C[a], 100 * run / tot))
ga = AD[m].astype(np.int64) - g; w = WT[m]; inside = (ga >= 0) & (ga < 2**32); print('\naddresses: in the game\'s memory %.0f %% of the waiting; the host\'s %.0f %%' % (100 * w[inside].sum() / tot, 100 * w[~inside].sum() / tot)); M = collections.Counter(); [M.update({a: b}) for a, b in zip((ga[inside] >> 20).tolist(), w[inside].tolist())]; print('   by megabyte:', ', '.join('%03Xxxxxx %.0f %%' % (a, 100 * v / tot) for a, v in M.most_common(12)))
L = ga[inside] >> 7; u, c = np.unique(L, return_counts=True); print('   %d lines of 128 bytes seen waiting %d times; those seen 5 times or more hold %.0f %%' % (len(u), len(L), 100 * c[c >= 5].sum() / len(L)))
