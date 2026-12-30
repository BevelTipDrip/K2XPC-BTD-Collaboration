"""How even the hand comes into the pictures (KZ_MOUSE_CUT, KZ_MOUSE_READER), from a .pace file: rows 10 (asked, cut, how far to the right, newest report), 3 (frame starts), 1 (present calls).

    py -3.14 kb/tools/k2xhand.py FILE.pace [from_s to_s]      a session (<captures>/frames/NAME.pace) or a run (<captures>/auto/NAME.pace); without times: 20 s at a time

Each picture's window is the time from the cut before to this one; it should be the time between two pictures. "without": the same from the moments the game asked, which is what it was before. Only pictures in which the mouse moved count, and "starts" compares frames with the mouse moving and
still: a fast mouse once made them uneven (issue mouse-window). Written 2026-12-29."""
import sys
import numpy as np
R = np.dtype([('kind', '<u4'), ('frame', '<u4'), ('v', '<u8', (5,))])
if len(sys.argv) < 2 or sys.argv[1] in ('-h', '--help'): sys.exit(__doc__)
raw = open(sys.argv[1], 'rb').read(); r = np.frombuffer(raw[:len(raw) // 48 * 48], R); h = r[r['kind'] == 10]['v'].astype(np.int64)
if not len(h): sys.exit('no rows 10: KZ_MOUSE_CUT was off, or an older version')
t, cut, x, new = h[:, 0] / 1e6, h[:, 1] / 1e6, h[:, 2] / 1e3, h[:, 3] / 1e6; start = np.sort(r[r['kind'] == 3]['v'][:, 0].astype(np.int64)) / 1e6; call = np.sort(r[r['kind'] == 1]['v'][:, 3].astype(np.int64)) / 1e6; t0 = min(t[0], call[0])
A = [(float(sys.argv[2]), float(sys.argv[3]))] if len(sys.argv) > 3 else [(a, a + 20) for a in np.arange(0, (t[-1] - t0) / 1e3, 20)]
print('seconds      pictures with the mouse moving | window off from the pictures\' time by over 0.5 / 1 ms, worst 1 %: with the cut | without | older by, ms | report too late | frame starts off by over 0.5 ms: mouse moving, still')
for a, b in A:
    m = (t > t0 + a * 1e3) & (t < t0 + b * 1e3); i = np.flatnonzero(m)
    if len(i) < 300: continue
    i = i[1:]; d = np.diff(call[(call > t0 + a * 1e3) & (call < t0 + b * 1e3)]); p = np.median(d) if len(d) else 0; moved = np.abs(x[i] - x[i - 1]) > 0; one = t[i] - t[i - 1] < 2.5 * p; k = i[moved & one]
    if len(k) < 200 or not p: print('%4.0f-%4.0f  %6d  too few' % (a, b, len(k))); continue
    w, o = np.abs(cut[k] - cut[k - 1] - p), np.abs(t[k] - t[k - 1] - p); age = t[k] - cut[k]; late = cut[k] > new[k] + .3
    s = start[(start > t0 + a * 1e3) & (start < t0 + b * 1e3)]; ds = np.abs(np.diff(s) - p); j = np.clip(np.searchsorted(t[i], s[1:]), 0, len(i) - 1); mv = np.convolve(moved, np.ones(9), 'same')[j] > 4; f = lambda q: 100 * (q > .5).mean() if len(q) > 100 else float('nan')
    print('%4.0f-%4.0f  %6d | %5.1f / %4.1f %%, %4.2f ms | %5.1f / %4.1f %%, %4.2f ms | %4.2f | %4.1f %% | %5.1f %%, %5.1f %%' % (a, b, len(k), 100 * (w > .5).mean(), 100 * (w > 1).mean(), np.percentile(w, 99), 100 * (o > .5).mean(), 100 * (o > 1).mean(), np.percentile(o, 99), np.median(age), 100 * late.mean(), f(ds[mv & (ds < 3 * p)]), f(ds[~mv & (ds < 3 * p)])))
