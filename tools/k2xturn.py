"""How evenly a steady turn of the mouse reaches the screen, for any version: runs of k2xauto.py with views pan/COUNTS/REPORTS (real mouse reports), KZ_LATENCY=1:  py -3.14 tools/k2xturn.py RUN [RUN ..]   from kb/. Made 2027-01-01.
For each picture: how far the view turned since the one before (the angle the game drew, "lat cam"), in ms of the hand's steady movement, against the time between the two on the screen. What is left is what the eye sees as judder. In pixels: at the middle of a picture 3840 wide with 95 degrees."""
import re, sys
import numpy as np
sys.path.insert(0, 'tools')
import k2xe2e as E
PX = 3840 / 2 / np.tan(np.radians(95 / 2)) * np.pi / 180


def turns(n, v):
    D = E.load(n); J, L, ours, cam, read, setflip, flip, call, ev = D; z = J['stretches'][v]; a, b = z['from'] / 1e6 + 500, z['to'] / 1e6 - 500; yaw = np.array([float(x) for x in re.findall(r'lat cam \d+ (-?[\d.]+)', L)])
    N = min(len(setflip), len(flip)); i = np.searchsorted(cam, np.r_[-np.inf, -np.inf, setflip[:N - 2]]); ok = (i < len(cam)) & np.isfinite(call[:N]) & (call[:N] > a) & (call[:N] < b); y, c = yaw[i[ok]], call[:N][ok]
    e = ev[(ev > a) & (ev < b)]; g = np.diff(e); fixed = abs(g.mean() - E.PANEL) < .006 and np.percentile(g, 99) < 4.45
    X = ev[np.searchsorted(ev, c + .2, 'right')] if fixed else c; seen = np.r_[X[1:] > X[:-1] + .05, True]; y, X = y[seen], X[seen]        # with G-Sync the picture begins right after the call, always as long after it
    d = (np.diff(y) + 540) % 360 - 180; t = np.diff(X); w = d.sum() / t.sum(); return d / w - t, d, t, w * 1000, fixed, ours


if __name__ == '__main__':
    for n in sys.argv[1:]:
        for v, z in enumerate(E.load(n)[0]['stretches']):
            if not re.match(r'pan/\d', z['view']): continue
            o, d, t, w, fixed, ours = turns(n, v); q = np.abs(o); px = PX * abs(w) / 1000
            print('%-9s %-14s %-8s %5d pictures, %4.0f degrees a second, %4.1f pixels a picture | off by over 0.5 ms %4.1f %%, over 1 ms %4.1f %%; middle %.2f, worst 1 %% %.2f ms = %.1f and %.1f pixels | screen %s' % (n, z['view'], 'ours' if ours else 'upstream', len(o), abs(w), px * t.mean(), 100 * (q > .5).mean(), 100 * (q > 1).mean(), np.median(q), np.percentile(q, 99), np.median(q) * px, np.percentile(q, 99) * px, 'fixed' if fixed else 'follows'))
