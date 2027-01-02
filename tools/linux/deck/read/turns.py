"""turns.py RUN..: two ways compared within one run, in turns of some seconds (KZ_MIND_TURNS; the log line "KZ_MIND_TURNS: from NS on, S s each, first as it was | changed"). On the way itself (RUN.json), without the first 0.4 s of each turn.
For each way: refreshes without a new picture; ms in hand between the queue thread and the screen (small: nearly late); the main thread's own work in each sixth of the time between two ticks; and the chance that such a difference comes from nothing
(the turns shuffled 5,000 times).  From kb/. Needs KZ_PACE_LOG with KZ_PACE_SHOWN, KZ_WAITS. Made 2027-01-02."""
import json, re, sys
import numpy as np
sys.path.insert(0, 'tools'); import k2xjobs as J
ROW = np.dtype([('kind', '<u4'), ('frame', '<u4'), ('v', '<u8', 5)]); WAYS = ('as it was', 'changed'); ALL = []
for n in sys.argv[1:]:
    p = '../captures/deck/%s' % n; s = json.load(open(p + '.json'))['stretches'][0]; z0, z1 = s['from'] / 1e6, s['to'] / 1e6; L = re.search(r'KZ_MIND_TURNS: from (\d+) on, ([\d.]+) s each, first (as it was|changed)', open(p + '.log', errors='replace').read())
    o, T, first = int(L[1]) / 1e6, float(L[2]) * 1e3, L[3] == 'changed'
    turn = lambda t: np.floor((np.asarray(t) - o) / T).astype(int); way = lambda t: (turn(t) % 2 == 1) != first; fresh = lambda t: (np.asarray(t) - o) % T > 400
    raw = open(p + '.pace', 'rb').read(); r = np.frombuffer(raw[:len(raw) // 48 * 48], ROW); k1, k4 = r[r['kind'] == 1], r[r['kind'] == 4]; v = k1['v'].astype('i8') / 1e6; w = (v[:, 3] > z0) & (v[:, 3] < z1)
    at = dict(zip(k4['frame'].tolist(), (k4['v'][:, 0] / 1e6).tolist())); X = np.array([at.get(int(q), np.nan) for q in k1['frame'][w]]); F = v[w][:, 0]; g = ~np.isnan(X); X, F = X[g], F[g]; i = np.argsort(X); X, F = X[i], F[i]
    e = np.r_[0, np.diff(X)]; miss = np.maximum(np.round(e / np.median(e[1:])) - 1, 0); hand = X - F; ok = fresh(F)
    names, E = J.load(p + '.waits'); K = J.KIND; a, b, k = E['t0'].astype('i8') / 1e6, E['t1'].astype('i8') / 1e6, E['kind']; W = k == K['MAIN_WAIT']; q = np.argsort(a[W]); wa, wb = a[W][q], b[W][q]; cw = np.r_[0, np.cumsum(wb - wa)]
    def work(x, y): u, c = np.searchsorted(wa, (x, y)); return (y - x) - (cw[c] - cw[u])
    ta = np.sort(a[k == K['TICK']]); ta = ta[(ta > z0) & (ta < z1 - 80)]; ta = ta[fresh(ta)]; print('%s: turns of %.0f s, first %s' % (n, T / 1e3, L[3]))
    for c in (False, True):
        m = ok & (way(F) == c); t = ta[way(ta) == c]; d = 66.7 / 6
        print('   %-9s %5d frames, %5.1f s | missed %2d | in hand: middle %.1f, lowest 5 %% %.1f, 1 %% %.1f; under 15 ms %.1f %% | own work after a tick, each 11.1 ms: %s' % (WAYS[c], m.sum(), m.sum() / 90, miss[m].sum(), np.median(hand[m]), *np.percentile(hand[m], (5, 1)), 100 * (hand[m] < 15).mean(), ' '.join('%.1f' % np.mean([work(x + d * u, x + d * (u + 1)) for x in t]) for u in range(6))))
    for u in np.unique(turn(F)):
        m = ok & (turn(F) == u)
        if m.sum() > 90: ALL.append((n, bool(way(F[m][0])), (hand[m] < 15).mean() * 100, np.percentile(hand[m], 5), miss[m].sum()))
C = np.array([x[1] for x in ALL]); rng = np.random.default_rng(1)
print('all runs together, %d turns as it was and %d changed:' % ((~C).sum(), C.sum()))
for j, what in ((2, 'frames with under 15 ms in hand, %'), (3, 'lowest 5 % in hand, ms'), (4, 'missed refreshes in a turn')):
    V = np.array([x[j] for x in ALL], float); d = V[C].mean() - V[~C].mean(); S = np.array([(lambda c: V[c].mean() - V[~c].mean())(rng.permutation(C)) for _ in range(5000)])
    print('   %-38s as it was %.2f, changed %.2f; by chance as far apart in %.0f %% of the cases' % (what, V[~C].mean(), V[C].mean(), 100 * (np.abs(S) >= abs(d)).mean()))
