"""The proof for k2xe2e.py: for every flick of a run (view flick, or pan/nudge: real mouse reports, which is the better test), when the picture on the monitor really turned, watched from outside (tools/capture/screenwatch.cpp, RUN.screen), against what the marks say:  py -3.14 tools/k2xwatch.py RUN [RUN ..]   from kb/. Made 2027-01-01.
The first picture whose strip changes far more than in the 0.3 s before the flick counts. Windows' time of it is when it was given to the screen. Same clock as the game's marks (QueryPerformanceCounter)."""
import os, re, sys
import numpy as np
sys.path.insert(0, 'tools')
import k2xe2e as E
for n in sys.argv[1:]:
    D = E.load(n); J, L, ours, cam, read, setflip, flip, call, ev = D; T = np.array([int(x) for x in re.findall(r'lat input (\d+)', L)], float) / 1e4
    s = np.fromfile(E.B + n + '.screen', np.dtype([('t', '<i8'), ('k', '<i8'), ('v', '<f4', (256,))])); t = s['t'] / 1e6; d = np.r_[0, np.abs(np.diff(s['v'], axis=0)).mean(1)]; z = J['stretches'][0]; a, b = z['from'] / 1e6, z['to'] / 1e6
    if os.path.exists(E.B + n + '.nudge'): T = np.array(open(E.B + n + '.nudge').read().split(), float) / 1e6        # real reports through Windows (view pan/nudge): the whole way from SendInput on
    T = T[(T > a + 300) & (T < b - 300)]
    N = min(len(setflip), len(flip)); i = np.searchsorted(cam, np.r_[-np.inf, -np.inf, setflip[:N - 2]]); R = np.where(i < len(cam), read[np.minimum(i, len(cam) - 1)], np.nan); seen, said, said1 = [], [], []
    e = ev[(ev > a) & (ev < b)]; g = np.diff(e); fixed = abs(g.mean() - E.PANEL) < .006 and np.percentile(g, 99) < 4.45
    for x in T:
        q = (t > x - 300) & (t < x); w = np.flatnonzero((t > x) & (t < x + 200))
        if q.sum() < 8 or not len(w): continue
        lim = max(d[q].mean() + 8 * d[q].std(), 3 * d[q].max(), .15); h = w[d[w] > lim]
        k = np.flatnonzero((R > x) & np.isfinite(call[:N]))
        if not len(h) or not len(k): continue
        seen.append(t[h[0]] - x)
        for o, to in ((0, said), (1, said1)):
            c = call[k[0] + o]; to.append((ev[np.searchsorted(ev, c + .2)] if fixed else ev[np.searchsorted(ev, c + .75 * E.PANEL)] - E.PANEL) - x)
    seen, said, said1 = map(np.array, (seen, said, said1)); f = lambda x: '%5.1f (%5.1f to %5.1f)' % tuple(np.percentile(x, (50, 10, 90)))
    print('%-12s %-8s %2d of %2d flicks: the picture turned %s ms after the hand; by the marks %s | seen minus said: %s; if the picture showed one read later: %s | screen %s, %.0f a second' % (n, 'ours' if ours else 'upstream', len(seen), len(T), f(seen), f(said), f(seen - said), f(seen - said1), 'fixed' if fixed else 'follows', 1000 / g.mean()))
