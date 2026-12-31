"""What reached the Deck's screen, at any refresh rate: for each view of a run how even the calls and the pictures shown are.  py -3.14 shown.py RUN [RUN ..]   needs KZ_PACE_SHOWN=1 (k2xdeck.py). Made 2026-12-31.
commands read: when the reader thread was through with a frame's commands (FLIP in a .waits file): uneven at 80 Hz, and nobody sees that. calls: how far apart the calls to show a picture are. shown: when gamescope says that it was on the screen; missed: refreshes without a new picture; left out: pictures of which it never said so."""
import json, sys
import numpy as np
ROW = np.dtype([('kind', '<u4'), ('frame', '<u4'), ('v', '<u8', 5)])
for n in sys.argv[1:]:
    j = json.load(open('../captures/deck/%s.json' % n)); raw = open('../captures/deck/%s.pace' % n, 'rb').read(); r = np.frombuffer(raw[:len(raw) // ROW.itemsize * ROW.itemsize], ROW)
    k1, k4 = r[r['kind'] == 1], r[r['kind'] == 4]; at = dict(zip(k4['frame'].tolist(), (k4['v'][:, 0] / 1e6).tolist())); p = k1['v'].astype(np.int64); X = np.array([at.get(int(x), np.nan) for x in k1['frame']])
    for s in j['stretches']:
        m = (p[:, 3] > s['from']) & (p[:, 3] < s['to']); F, C, S = p[m, 0] / 1e6, p[m, 3] / 1e6, X[m]; ok = ~np.isnan(S); d, e = np.diff(C), np.diff(S[ok]); T = np.median(e) if len(e) else np.nan; lows = lambda x: '%.0f / %.0f' % tuple(1000 / np.mean(np.sort(x)[-max(1, int(len(x) * q)):]) for q in (.01, .001))
        flips = np.diff(F)
        print('%-7s %-13s %5d pictures, refresh %.2f ms | calls %.1f a second, 1 %% / 0.1 %% low %s, p5 to p95 %.1f to %.1f ms | commands read to the end p5 to p95 %.1f to %.1f | shown: 1 %% / 0.1 %% low %s, missed %d, left out %d | call to screen %.1f ms'
              % (n, s['view'], m.sum(), T, 1000 / d.mean(), lows(d), *np.percentile(d, (5, 95)), *np.percentile(flips, (5, 95)), lows(e), np.maximum(np.round(e / T) - 1, 0).sum(), (~ok).sum(), np.nanmedian(S - C)))
