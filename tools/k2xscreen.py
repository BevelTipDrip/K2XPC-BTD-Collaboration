"""How even the frames are on the way to the screen, from a KZ_PACE_LOG file (even-pace): when the queue thread got to each, when the card was done, when it was handed over, and the monitor's refreshes.

    py -3.14 kb/tools/k2xscreen.py NAME[:VIEW] ...     runs of k2xauto.py made with --set KZ_PACE_LOG=<captures>/auto/NAME.pace; VIEW 0 (first) or 1
    py -3.14 kb/tools/k2xscreen.py FILE.pace           a whole file

For each: the time from one to the next (average rate, 1 % and 0.1 % low), its change from frame to frame (99 %, share over 0.5 and 1 ms), and how the time from the call to the refresh varies.
"step wrong" is what a moving picture shows wrong: the game's own step of time against the time between the two refreshes that show it (standard deviation, and 99 %).
With a variable refresh rate a refresh comes with each frame; at a fixed one the refreshes are even and say nothing (the tool says which). Written 2026-12-24.
"""
import json
import os
import sys

import numpy as np

T = np.dtype([('kind', '<u4'), ('frame', '<u4'), ('a', '<u8'), ('b', '<u8'), ('c', '<u8'), ('d', '<u8'), ('e', '<u8')])
AUTO = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'captures', 'auto')


def load(what):
    name, _, view = what.partition(':') if not os.path.exists(what) else (what, '', '')
    path = name if os.path.exists(name) else os.path.join(AUTO, name + '.pace')
    with open(path, 'rb') as f:
        raw = f.read()
    r = np.frombuffer(raw[:len(raw) // T.itemsize * T.itemsize], T)
    js = os.path.join(AUTO, os.path.basename(name).replace('.pace', '') + '.json')
    if os.path.exists(js):
        s = json.load(open(js))['stretches'][int(view or 0)]
        r = r[(np.where(r['kind'] == 1, r['d'], r['a']) >= s['from']) & (np.where(r['kind'] == 1, r['d'], r['a']) < s['to'])]
    return r


def line(name, t):
    d = np.diff(t.astype(np.int64)) / 1e6
    c = np.abs(np.diff(d))
    print('  %-26s %6.1f | %5.1f %5.1f | %5.2f | %4.1f %% %4.1f %% | %.2f' % (name, 1000 / d.mean(), 1000 / np.percentile(d, 99), 1000 / np.percentile(d, 99.9), np.percentile(c, 99), 100 * (c > .5).mean(), 100 * (c > 1).mean(), d.std()))


def show(what):
    r = load(what)
    f, v, g = r[r['kind'] == 1], r[r['kind'] == 2], r[r['kind'] == 3]
    print('%s: %d frames, %d refreshes' % (what, len(f), len(v)))
    print('  %-26s %6s | %5s %5s | %5s | %6s %6s | sd' % ('from one to the next', 'fps', '1 %', '0.1 %', 'ch99', '>0.5', '>1 ms'))
    line('queue thread, flip', f['a'])
    if f['b'].any():
        line('the card is done', f['b'])
    line('handed over (call)', f['d'])
    if len(v) < 100:
        return
    line('refresh of the monitor', v['a'])
    vt = v['a'].astype(np.int64)
    call = f['d'].astype(np.int64)
    k = np.searchsorted(vt, call, 'right')
    ok = k < len(vt)
    w = (vt[np.minimum(k, len(vt) - 1)] - call)[ok] / 1e6
    print('  the call itself: middle %.2f, 99 %% %.2f ms; call to the end of the next refresh: middle %.2f, 1 %% %.2f, 99 %% %.2f ms, sd %.2f; flip to call %.2f ms' % (np.median((f['e'] - f['d']) / 1e6), np.percentile((f['e'] - f['d']) / 1e6, 99), np.median(w), np.percentile(w, 1), np.percentile(w, 99), w.std(), np.median((f['d'].astype(np.int64) - f['a'].astype(np.int64)) / 1e6)))
    if f['c'].any():
        print('  in hand (done until due): middle %.2f, 1 %% %.2f ms; too late to wait: %.1f %%' % (np.median((f['c'].astype(np.int64) - f['b'].astype(np.int64)) / 1e6), np.percentile((f['c'].astype(np.int64) - f['b'].astype(np.int64)) / 1e6, 1), 100 * (f['c'] <= f['b']).mean()))
    ratio = len(v) / len(f)
    dv = np.diff(vt) / 1e6
    if ratio > 1.2 or ratio < 0.8:
        print('  the refreshes do not follow the frames (%.2f a frame, middle %.3f ms, sd %.3f)' % (ratio, np.median(dv), dv.std()))
    if len(g) > 100:                                             # the game's step n is shown by call n + lag: the lag that fits best
        gt, gh = g['b'].astype(np.int64) / 1e3, g['a'].astype(np.int64)
        first = np.searchsorted(call, gh)                        # the first call after each step
        best = None
        for lag in range(0, 6):
            i = first + lag
            i = i[(i < len(call))]
            n = len(i)
            j = i[0] + np.arange(n)                              # one call a step
            j = j[j < len(call)]
            e = np.diff(call[j]) / 1e6 - np.diff(gt[:len(j)])
            if best is None or np.percentile(np.abs(e), 90) < best[0]:
                best = (np.percentile(np.abs(e), 90), lag, e, (call[j] - gh[:len(j)]) / 1e6)
        _, lag, e, late = best
        print('  step wrong: sd %.2f, 99 %% %.2f ms; the game\'s own steps: sd %.2f; from the step to the call %.1f ms' % (e.std(), np.percentile(np.abs(e), 99), np.diff(gt).std(), np.median(late)))


if __name__ == '__main__':
    if len(sys.argv) < 2 or sys.argv[1] in ('-h', '--help'):
        print(__doc__)
    else:
        for x in sys.argv[1:]:
            show(x)
