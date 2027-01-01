"""From the hand to the screen, for ours and for upstream's 1.3.1 and later, from the recordings of k2xauto.py (KZ_LATENCY=1, KZ_PACE_LOG, K2X_REFRESH=1):  py -3.14 tools/k2xe2e.py RUN [RUN ..]   from kb/. Made 2027-01-01.

Measured: from any moment at which the hand moves, until the first picture that holds the movement begins to be drawn on the panel. In it: the wait for the next read, the game's two steps, drawing, waiting in line, the limiter, the screen. NOT in it: the mouse and USB, Windows' way to the
game, the panel's own way from top to bottom (4.2 ms at 240 Hz) and its response: the same for every version.
k2xlatency.py (2026-12-29) is wrong for these runs: it takes upstream's mark before the call (1.4 ms early since its presenting thread), takes a refresh at a fixed rate for the end of the picture that only begins with it, and sorts our cut (older than the moment it is asked for) into the frame before.
  the read      upstream: when the camera asks (it takes all that has arrived). Ours: the cut (rows 10), up to which the reports count
  the frame     picture k shows what was read before the game's flip k - 1 (proven with pictures, docs/latency-test-plan.md, 8); the game's flips and the queue's are counted
  the call      right before vkQueuePresentKHR: upstream's records 9, our rows 1; in both the card has finished the picture by then
  the screen    a refresh that follows the pictures (G-Sync): the event at which the picture's way ends, less 4.17 ms. A fixed one: the first refresh after the call; of several pictures before one refresh only the last is seen"""
import json, os, re, sys
import numpy as np
B = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'captures', 'auto') + os.sep
ROW = np.dtype([('kind', '<u4'), ('frame', '<u4'), ('v', '<u8', (5,))]); PANEL = 1000 / 240


def load(n):
    J, L = json.load(open(B + n + '.json')), open(B + n + '.log', encoding='utf-8', errors='replace').read(); ours = 'BTD Edition' in L
    t = lambda w: np.array([int(x) for x in re.findall(w + r' (\d+)', L)], float) / 1e4; cam, setflip, flip = t('lat cam'), t('lat setflip'), t('lat flip'); raw = open(B + n + '.pace', 'rb').read(); call = np.full(len(flip), np.nan); read = cam.copy()
    if ours:
        r = np.frombuffer(raw[:len(raw) // 48 * 48], ROW); p = r[r['kind'] == 1]['v'].astype(np.int64) / 1e6; k = np.searchsorted(flip, p[:, 0] + .5) - 1; ok = (k >= 0) & (np.abs(flip[np.maximum(k, 0)] - p[:, 0]) < 1.5); call[k[ok]] = p[ok, 3]
        h = r[r['kind'] == 10]['v'].astype(np.int64) / 1e6
        if len(h): i = np.searchsorted(h[:, 0], cam + .05, 'right') - 1; good = (i >= 0) & (cam - h[np.maximum(i, 0), 0] < 4); read[good] = h[i[good], 1]
    else:
        d = np.frombuffer(raw[:len(raw) // 24 * 24], '<u8').reshape(-1, 3); c = np.sort(d[(d[:, 0] >> 32) == 9][:, 1].astype(np.int64)) / 1e6; j = 0
        for k in range(len(flip)):
            while j < len(c) and c[j] < flip[k]: j += 1
            if j < len(c) and c[j] - flip[k] < 60: call[k] = c[j]; j += 1
    return J, L, ours, cam, read, setflip, flip, call, np.sort(np.load(B + n + '.refresh.npy').astype(np.int64)) / 1e6


def stretch(D, a, b):
    J, L, ours, cam, read, setflip, flip, call, ev = D; n = min(len(setflip), len(flip)); s = setflip[:n]
    i = np.searchsorted(cam, np.r_[-np.inf, -np.inf, s[:-2]]); ok = i < len(cam); R = np.where(ok, read[np.minimum(i, len(cam) - 1)], np.nan); asked = np.where(ok, cam[np.minimum(i, len(cam) - 1)], np.nan); R[asked > np.r_[np.nan, s[:-1]]] = np.nan
    w = (call[:n] > a) & (call[:n] < b); whole = np.isfinite(R[w]).mean(); w &= np.isfinite(R); c, r, f = call[:n][w], R[w], flip[:n][w]
    e = ev[(ev > a) & (ev < b)]; g = np.diff(e); fixed = abs(g.mean() - PANEL) < .006 and np.percentile(g, 99) < 4.45       # every refresh at the screen's highest rate: it does not follow the pictures
    if fixed: q = np.searchsorted(ev, c + .2, 'right'); X = ev[np.minimum(q, len(ev) - 1)]
    else:                                                       # the event that ends the picture's way: 4.2 ms and a little after the call
        q = np.searchsorted(ev, c + .75 * PANEL, 'right'); X = ev[np.minimum(q, len(ev) - 1)] - PANEL
    o = np.argsort(c); c, r, f, X = c[o], r[o], f[o], X[o]; seen = np.r_[X[1:] > X[:-1] + .05, True]; r, X, f, c = r[seen], X[seen], f[seen], c[seen]; r = np.maximum.accumulate(r)
    t = np.arange(r[0], r[-1] - 60, .05); k = np.searchsorted(r, t); return X[k] - t, X - r, c - f, X - c, fixed, whole, len(c)


if __name__ == '__main__':
    print('hand to screen, ms: middle | the worst 10 %, 5 %, 1 %, 0.1 % | of it, middle: read to screen; commands to the call; the call to the screen')
    for n in sys.argv[1:]:
        if not os.path.exists(B + n + '.json'): print(n, 'not there'); continue
        D = load(n)
        for z in D[0]['stretches']:
            a, b = z['from'] / 1e6, z['to'] / 1e6
            if z['view'].startswith('route/'): b = a; a -= float(re.search(r'route: \d+ places, .* ([\d.]+) s', D[1]).group(1)) * 1e3
            H, R, Q, S, fixed, whole, k = stretch(D, a, b)
            print('%-14s %-17s %-8s %5.1f | %5.1f %5.1f %5.1f %5.1f | %5.1f %5.1f %5.1f | screen %s, %d pictures, read known for %.0f %%' % (n, z['view'], 'ours' if D[2] else 'upstream', *np.percentile(H, (50, 90, 95, 99, 99.9)), np.median(R), np.median(Q), np.median(S), 'fixed' if fixed else 'follows', k, 100 * whole))
