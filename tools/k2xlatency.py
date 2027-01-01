"""From the hand to the screen: how late a turn of the view is seen, and how even the pictures come. For the author's build and ours alike.

**Since 2027-01-01 use k2xe2e.py**: this one is wrong for upstream from 1.1.7 on, for a screen at a fixed rate, and for ours with KZ_MOUSE_CUT (docs/data/upstream-1.3.1-2027-01-01.txt, 3).

    py -3.14 kb/tools/k2xlatency.py RUN [RUN ..]    runs of k2xauto.py with K2X_REFRESH=1 and KZ_LATENCY=1,KZ_PRESENT_LOG=1 (ours with the presenting thread: KZ_PACE_LOG=<captures>/auto/RUN.pace, too)
    py -3.14 kb/tools/k2xlatency.py --test          made-up runs whose answer is known

The marks are the author's (upstream's docs/INPUT.md): "lat cam" (the input is read for a frame), "lat setflip" (the game is done with it), "lat flip" (its last commands), "present"; frames are linked by counting them, never by likeness.
Shown: the refresh event that ends the frame's way onto the panel, less 4.2 ms (docs/latency-test-plan.md). USB, Windows and the panel itself are not in it; they are the same for every build.
  input to screen  an input at any moment, until it is seen: with the wait for the next read, and with what is left out or held in between
  read to screen   from the frame's read of the input on
  age              how old the picture is that stands on the screen, over time
Written 2026-12-29 (input-latency)."""
import json
import os
import re
import sys

import numpy as np

AUTO = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'captures', 'auto')
ROW = np.dtype([('kind', '<u4'), ('frame', '<u4'), ('v', '<u8', 5)])
PANEL = 4.2                                                     # ms: an event ends the picture's way onto the panel
P = (50, 90, 95, 99, 99.9)
# BEHIND: the engine is one frame deeper than the order of the marks says. 130 pictures round 26 flicks (the author's 1.1.4, KZ_SHOT=2, run la-2, 2026-12-29): their shift goes with the angle read before setflip k - 1 (correlation 0.998, 0.8 of 640
# pixels off), not k (0.975) nor k - 2 (0.971). His latgaps.py takes the first flip after the camera's setflip: it leaves out that frame, and each one that waits in the queue.


def gap(ev, c):
    """ms after a call that part the refresh of the frame before from the frame's own: where fewest lie, 1.5 to 4.5 ms after it."""
    q = np.searchsorted(ev, c, 'right')
    o = np.concatenate([ev[np.minimum(q + i, len(ev) - 1)] - c for i in (0, 1)])
    at = np.arange(1.75, 4.3, .05)
    return at[np.argmin([(np.abs(o - x) < .3).sum() + 1e-3 * abs(x - 2.5) for x in at])]


def marks(text, pace=None):
    """ms: {input, cam: (t, yaw), setflip, flip, call}. call[k] belongs to flip[k]; nan: never presented."""
    t = lambda w: np.array([int(x) for x in re.findall(r'(?m)^.*?\b%s (\d+)' % w, text)], float) / 1e4
    cam = np.array([(int(a) / 1e4, float(b)) for a, b in re.findall(r'lat cam (\d+) (-?[\d.]+)', text)]).reshape(-1, 2)
    if not len(cam):
        cam = np.array([(int(a) / 1e4, float(b)) for a, b in re.findall(r'lat view (\d+) (-?[\d.]+)', text)]).reshape(-1, 2)
    cuts, k = np.array([int(a) / 1e4 for a in re.findall(r'lat cut (\d+)', text)]), None          # KZ_MOUSE_CUT: the hand counts up to a moment before it is asked for: that is the reading (the mark comes before the frame's camera, up to a frame older)
    if len(cuts) and len(cam):
        k = np.clip(np.searchsorted(cuts, cam[:, 0], 'right') - 1, 0, len(cuts) - 1)
        cam = np.column_stack([np.where(cam[:, 0] - cuts[k] < 14, cuts[k], cam[:, 0]), cam[:, 1]])
    setflip, flip = t('lat setflip'), t('lat flip')
    call = np.full(len(flip), np.nan)
    if pace is not None and len(pace):                          # ours: each row says which flip it was
        f, c = pace['v'][:, 0].astype(np.int64) / 1e6, pace['v'][:, 3].astype(np.int64) / 1e6
        k = np.searchsorted(flip, f + .5) - 1
        ok = (k >= 0) & (np.abs(flip[np.maximum(k, 0)] - f) < 1.5)
        call[k[ok]] = c[ok]
    else:                                                       # the author's: the next present after the flip, each only once
        c, j = t(r'\] present'), 0
        if len(c) < len(flip) / 2:                             # since 1.1.5 his presenting thread leaves only the mark after the call
            c = t('lat present')
        for k in range(len(flip)):
            while j < len(c) and c[j] < flip[k]:
                j += 1
            if j < len(c) and c[j] - flip[k] < 60:
                call[k] = c[j]
                j += 1
    return dict(input=t('lat input'), cam=cam, setflip=setflip, flip=flip, call=call)


def frames(m, ev):
    """For each frame of the game: when its input was read, the call, its own refresh, whether it was seen."""
    n = min(len(m['setflip']), len(m['flip']))
    s = m['setflip'][:n]
    i = np.searchsorted(m['cam'][:, 0], np.r_[-np.inf, -np.inf, s[:-2]])   # flip k shows what was read before setflip k - 1, the one before its own: proven with pictures, see BEHIND
    read = np.where(i < len(m['cam']), m['cam'][np.minimum(i, len(m['cam']) - 1), 0], np.nan)
    read[read > np.r_[np.nan, s[:-1]]] = np.nan
    return read, s, m['flip'][:n], m['call'][:n], i


def own(call, ev, g):
    k = np.searchsorted(ev, call + g, 'right')
    return np.where(k < len(ev), ev[np.minimum(k, len(ev) - 1)], np.nan)


def view(m, ev, a, b):
    read, s, flip, call, i = frames(m, ev)
    w = np.isfinite(read) & np.isfinite(call) & (call > a) & (call < b)
    if w.sum() < 100:
        return None
    g = gap(ev, call[w])
    e = own(call, ev, g)
    w &= np.isfinite(e)
    read, call, e, flip, cam = read[w], call[w], e[w], flip[w], i[w]
    seen = np.r_[e[1:] > e[:-1] + .05, True]                     # two frames before one refresh: only the later is seen
    R, X = read[seen], e[seen] - PANEL
    t = np.arange(R[0], R[-1] - 50, .1)
    nxt = np.searchsorted(R, t)
    k = np.searchsorted(X, np.arange(X[0], X[-1], .1), 'right') - 1
    d, c = np.diff(X), np.diff(call)
    wrong = np.abs(d - np.diff(R))
    hit = []                                                    # the flicks: is the turn in the frame that the marks say?
    yaw, T = m['cam'][:, 1], m['cam'][:, 0]
    for x in m['input'][(m['input'] > a) & (m['input'] < b)]:
        q = np.searchsorted(T, x)
        if 0 < q < len(T) - 60:
            moved = np.flatnonzero(np.abs(yaw[q:q + 60] - yaw[q - 1]) > .02)
            if len(moved):
                hit.append(T[q + moved[0]] - x)
    return dict(n=len(R), gap=g, read=X - R, whole=X[nxt] - t, age=np.arange(X[0], X[-1], .1) - R[k], call=c, shown=d, wrong=wrong, unseen=1 - seen.mean(), hit=np.array(hit), cmd=X - flip[seen], period=np.median(d))


def low(d, q):
    return 1000 / np.percentile(d, q)


def show(name, v, r):
    f = lambda x: ' '.join('%6.1f' % y for y in np.percentile(x, P))
    print('%-10s %-6s %6d frames, %5.1f shown a second | input to screen %s | read to screen %s | age %s | last commands to screen %5.1f' % (
        name, v, r['n'], 1000 / r['shown'].mean(), f(r['whole']), f(r['read']), f(r['age']), np.median(r['cmd'])))
    print('%-17s shown: 1 %% %5.0f, 0.1 %% %5.0f, longest %5.1f ms, over 1.5 periods %.2f %% | calls: 1 %% %5.0f, 0.1 %% %5.0f | turned by the hand, shown wrong by over 0.25 ms %4.1f %%, over 1 ms %4.1f %% | never seen %.2f %% | %d flicks: turned %s ms after the hand%s' % (
        '', low(r['shown'], 99), low(r['shown'], 99.9), r['shown'].max(), 100 * (r['shown'] > 1.5 * r['period']).mean(), low(r['call'], 99), low(r['call'], 99.9), 100 * (r['wrong'] > .25).mean(), 100 * (r['wrong'] > 1).mean(),
        100 * r['unseen'], len(r['hit']), '%.1f (%.1f to %.1f)' % tuple(np.percentile(r['hit'], (50, 5, 95))) if len(r['hit']) else '-', '' if r['n'] >= 10000 else ' | under 10,000 frames: the 0.1 %% rests on %d' % max(1, r['n'] // 1000)))


def test():
    rng, bad = np.random.default_rng(1), 0
    for period, ahead, done in ((16.683, 0, 1.0), (16.683, 1, 0.0), (4.22, 0, .9), (4.22, 1, 0.0), (8.34, 0, 2.0)):
        n = 6000
        blank = 1000 + np.arange(n) * period
        read = blank - 3 + rng.normal(0, .1, n)                  # read 3 ms before the blank that lets the frame go, or a period earlier
        flip, r = blank + .5 + rng.normal(0, .05, n), read - ahead * period
        call = flip + 1
        end = call + done + 5
        miss = rng.random(n) < .01
        end[miss] += .5 * period if period > 6 else 0
        L = []
        for k in range(n):
            r0 = r[k] - period                                   # as the engine does: read a frame before its own setflip
            L += [(r0, 'lat cam %d %.4f' % (r0 * 1e4, 0)), (r[k] + 2, 'lat setflip %d' % ((r[k] + 2) * 1e4)), (flip[k], 'lat flip %d' % (flip[k] * 1e4)), (call[k], 'present %d' % (call[k] * 1e4))]
        text = '\n'.join('  12 [0] ' + s for _, s in sorted(L))
        got = view(marks(text), np.sort(end), 2000, 1000 + (n - 50) * period)
        want = np.median(end - PANEL - r) + period
        whole = want + period / 2
        ok = abs(np.median(got['read']) - want) < .1 and abs(np.median(got['whole']) - whole) < .2
        bad += not ok
        print('period %6.2f, %d period(s) early, done %.1f ms after the call: read to screen %.2f, should be %.2f; input to screen %.2f, should be %.2f: %s' % (period, ahead, done, np.median(got['read']), want, np.median(got['whole']), whole, 'right' if ok else 'WRONG'))
    sys.exit(bad)


def main():
    if len(sys.argv) < 2 or sys.argv[1] in ('-h', '--help'):
        sys.exit(__doc__)
    if sys.argv[1] == '--test':
        test()
    print('ms, each: middle, then the worst 10 %, 5 %, 1 %, 0.1 %')
    for n in sys.argv[1:]:
        at = lambda x: os.path.join(AUTO, n + x)
        text = open(at('.log'), encoding='utf-8', errors='replace').read()
        pace = np.fromfile(at('.pace'), ROW) if os.path.exists(at('.pace')) and os.path.getsize(at('.pace')) % ROW.itemsize == 0 else None
        ev = np.load(at('.refresh.npy')).astype(np.int64) / 1e6 if os.path.exists(at('.refresh.npy')) else np.sort(pace['v'][pace['kind'] == 2][:, 0].astype(np.int64)) / 1e6
        m = marks(text, pace[pace['kind'] == 1] if pace is not None else None)
        late = re.findall(r'jit: (late|flip)', text)
        for z in json.load(open(at('.json')))['stretches']:
            r = view(m, ev, z['from'] / 1e6, z['to'] / 1e6)
            show(n, z['view'], r) if r else print(n, z['view'], 'too few frames with marks: %d reads, %d flips, %d calls' % (len(m['cam']), len(m['flip']), np.isfinite(m['call']).sum()))
        if late:
            print('%-17s input wait: %.1f %% of the frames came after their blank' % ('', 100 * late.count('late') / len(late)))


if __name__ == '__main__':
    main()
