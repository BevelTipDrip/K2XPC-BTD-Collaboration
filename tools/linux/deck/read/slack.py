"""slack.py FILE.pace ..: does each frame have the next refresh or one after that? By blocks of ten seconds: from the end of a frame's commands (the queue thread) to its hand-over, from there to the screen, the hand-overs that came
more than 2 ms off the usual step, and what of it moved by most of a refresh. A frame more or less in the pipe looks the same on every counter: it shows here, and in how many frames of a heavy scene come too late."""
import sys
import numpy as np
R = np.dtype([('kind', '<u4'), ('frame', '<u4'), ('v', '<u8', (5,))])
for f in sys.argv[1:]:
    raw = open(f, 'rb').read(); r = np.frombuffer(raw[:len(raw) // 48 * 48], R); k = r[r['kind'] == 1]; F = k['v'][:, 0].astype(np.int64) / 1e6; C = k['v'][:, 3].astype(np.int64) / 1e6
    s = r[r['kind'] == 4]; S = {int(a): int(b) / 1e6 for a, b in zip(s['frame'], s['v'][:, 0])}; X = np.array([S.get(int(a), np.nan) for a in k['frame']]); o = np.argsort(C); F, C, X = F[o], C[o], X[o]; t = (C - C[0]) / 1000; print(f.replace('\\', '/').split('/')[-1], len(C), 'frames; left out', int((r['kind'] == 8).sum()))
    was = None
    for a in np.arange(0, t[-1], 10):
        m = (t >= a) & (t < a + 10)
        if m.sum() < 100:
            continue
        w = C[m] - F[m]; d = np.diff(C[m]); x = X[m] - C[m]; x = x[np.isfinite(x)]; q = np.median(w)
        print('%5.0f s %4d frames, step %5.2f | commands to hand-over %5.1f (10-90 %%: %5.1f to %5.1f) | to the screen %5.1f | off by over 2 ms %3d%s' % (a, m.sum(), np.median(d), q, *np.percentile(w, [10, 90]), np.median(x) if len(x) else np.nan, (np.abs(d - np.median(d)) > 2).sum(), '   <<<' if was is not None and abs(q - was) > 9 else '')); was = q
