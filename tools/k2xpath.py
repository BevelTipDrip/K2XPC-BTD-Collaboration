"""What sets the length of the frames: the critical path. Walks backwards through a KZ_WAITS recording (work branch, KZ_WAITS_JOBS=1), from the last flip to the first: at each moment one thread is what everything else waits for, and
where that thread had been waiting itself, the walk goes on with whoever ended the wait. So every millisecond has one owner, and the sum is the length of the frames.

    py -3.14 kb/tools/k2xpath.py NAME[:VIEW] [--long | --bands]     a run of k2xauto.py --jobs; --long: the longest tenth of the frames beside the middle ones

Shortening what is on the path shortens the frame, until another path is the longest; what is not on it can take as long as it likes. "in reserve" says how near the next one is: how long each thread and the card are busy in a frame.
Owners: main thread; the draw-list tasks by name (SPU); groups of jobs the main thread waits for; the thread that reads the commands; the one that draws; the card (only if something waited for it); hand-overs between them.
Written 2026-12-25 (gpu-starved). Needs numpy.
"""
import argparse
import collections
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import k2xidle as I  # noqa: E402

LISTS = ('elf13', 'elf11', 'elf08', 'elf07', 'elf09', 'elf06')
WHAT = dict(I.J.PROGRAMS)
GROUPS = {0x4E0E00: ('particles', ('wws01', 'wws02', 'wws03')), 0x45AA00: ('decals', ('wws00',)), 0x507C9C: ('physics', ('elf00', 'elf01', 'elf02', 'elf04')), 0x4FBEB8: ('physics', ('elf00', 'elf01', 'elf02', 'elf04', 'wws04'))}


class Side:
    """The waits of one thread, in order."""

    def __init__(self, e, kinds):
        x = e[np.isin(e['kind'], [I.K[k] for k in kinds])]
        x = x[np.argsort(x['t1'], kind='stable')]
        self.x, self.a, self.b = x, x['t0'].astype(np.int64), x['t1'].astype(np.int64)

    def last(self, t):
        i = int(np.searchsorted(self.b, t, 'right')) - 1
        return i if i >= 0 else None


def bands(flips, path, blocks, ticks, turn=None):
    d, fr = np.diff(flips) / 1e6, np.concatenate([np.arange(lo, hi) for lo, hi in blocks])
    since = np.full(len(d), 99.)
    k = np.searchsorted(ticks, flips[1:], 'right') - 1
    since[k >= 0] = (flips[1:][k >= 0] - ticks[k[k >= 0]]) / 1e6
    near, inside = (since >= 3) & (since < 13), np.zeros(len(d), bool)
    inside[fr] = True
    if turn is not None:
        inside &= (flips[1:] // 2000000000 % 2 == turn) & (flips[1:] % 2000000000 > 60000000)
    g = [('to 4.4', inside & (d <= 4.4) & ~near), ('4.5-5.5', inside & (d > 4.5) & (d <= 5.5) & ~near), ('over 5.5', inside & (d > 5.5) & ~near), ('tick 4.5-5.5', inside & (d > 4.5) & (d <= 5.5) & near), ('tick over 5.5', inside & (d > 5.5) & near)]
    c = np.zeros((len(d), 0))
    names, rows = {}, []
    for u, v, w in path:
        if w not in names:
            names[w] = len(rows)
            rows.append(np.zeros(len(d)))
        i = int(np.searchsorted(flips, u, 'right')) - 1
        while u < v and 0 <= i < len(d):
            y = min(v, flips[i + 1])
            rows[names[w]][i] += (y - u) / 1e6
            u, i = y, i + 1
    print('  %-50s' % 'frames of (ms)' + ''.join('%14s' % n for n, _ in g))
    print('  %-50s' % 'how many' + ''.join('%14d' % q.sum() for _, q in g))
    print('  %-50s' % 'lost beyond 4.22 ms, together' + ''.join('%14.0f' % (d[q] - 4.22).sum() for _, q in g))
    m = {w: [rows[j][q].mean() if q.any() else 0 for _, q in g] for w, j in names.items()}
    for w in sorted(m, key=lambda w: -max(m[w])):
        if max(m[w]) > .05:
            print('  %-50s' % w[:50] + ''.join('%14.2f' % x for x in m[w]))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('what')
    p.add_argument('--long', action='store_true')
    p.add_argument('--turn', type=int, choices=(0, 1), help='with --bands: only frames of the turns of two seconds in which a test switch is off (0) or on (1)')
    p.add_argument('--bands', action='store_true', help='all frames, by length and by whether a logic tick has just been: what is on the path, ms a frame')
    a = p.parse_args()
    names, e = I.load(a.what)
    flips = I.spans(e, 'FLIP')['t0'].astype(np.int64)
    jobs = I.spans(e, 'JOB')
    jn = np.array([names[k] for k in jobs['name']])
    j0, j1 = jobs['t0'].astype(np.int64), jobs['t1'].astype(np.int64)
    m = Side(e, ['MAIN_WAIT', 'REPORT_WAIT', 'PAGE_WAIT'])
    two = len(I.spans(e, 'QUEUE_STAGE')) > 0
    draw = Side(e, ['QUEUE_STAGE', 'GPU_WAIT'] if two else ['QUEUE_JOB', 'QUEUE_LABEL', 'QUEUE_IDLE', 'QUEUE_ASIDE', 'GPU_WAIT'])
    read = Side(e, ['QUEUE_JOB', 'QUEUE_LABEL', 'QUEUE_IDLE', 'QUEUE_ASIDE'])
    sel = {k: np.where(jn == k)[0] for k in set(jn)}
    ends = {k: (np.sort(j1[v]), v[np.argsort(j1[v])]) for k, v in sel.items()}
    starts = {k: (np.sort(j0[v]), v[np.argsort(j0[v])]) for k, v in sel.items()}

    def ended(kinds, t, slack=20000):                          # the last job of these to end by t
        best = None
        for k in kinds:
            if k in ends:
                i = int(np.searchsorted(ends[k][0], t + slack, 'right')) - 1
                if i >= 0 and (best is None or j1[ends[k][1][i]] > j1[best]):
                    best = ends[k][1][i]
        return best

    def running(kinds, t):                                     # the one of these at work at t, the longest
        best = None
        for k in kinds:
            if k in starts:
                i = int(np.searchsorted(starts[k][0], t, 'right')) - 1
                for q in range(max(0, i - 2), i + 1):
                    c = starts[k][1][q]
                    if j1[c] >= t and (best is None or j0[c] < j0[best]):
                        best = c
        return best
    has = np.zeros(len(flips), bool)
    has[np.unique(np.clip(np.searchsorted(flips, j0), 0, len(flips) - 1))] = True
    blocks, i = [], 0
    while i < len(flips):
        if has[i]:
            k = i
            while k + 1 < len(flips) and has[k + 1]:
                k += 1
            if k - i > 40:
                blocks.append((i + 4, k - 4))
            i = k
        i += 1
    path = []                                                  # (from, to, owner), backwards
    for lo, hi in blocks:
        t, who, stop, steps = flips[hi], 'draw', flips[lo], 0

        def put(u, v, w):
            if v > u:
                path.append((max(u, stop), v, w))
        while t > stop and steps < 200000:
            steps += 1
            if who == 'draw' or who == 'read':
                s = draw if who == 'draw' else read
                w = s.last(t)
                if w is None:
                    break
                name = 'drawing thread' if who == 'draw' and two else 'reading thread' if who == 'read' else 'queue thread (reads and draws)'
                put(s.b[w], t, name)
                t, kind = min(t, s.b[w]), int(s.x['kind'][w])
                if kind == I.K['GPU_WAIT']:
                    put(s.a[w], t, 'the card')
                    t = s.a[w]
                elif kind == I.K.get('QUEUE_STAGE', -1):
                    who = 'read'
                    if read.last(t) is None:
                        break
                elif kind == I.K['QUEUE_JOB']:
                    k = running(('elf08', 'elf07', 'elf06', 'elf09'), t)
                    if k is None:
                        k = ended(('elf08', 'elf07', 'elf06', 'elf09', 'elf13'), t)
                        if k is None or t - j1[k] > 300000:
                            put(s.a[w], t, 'waits for commands, cause not seen')
                            t = s.a[w]
                            continue
                        put(j1[k], t, 'hand-over: task to queue')
                    who, t = ('job', k), min(t, j1[k])
                else:
                    who = 'main'
            elif who == 'main':
                w = m.last(t)
                if w is None:
                    break
                put(m.b[w], t, 'main thread')
                t, at = min(t, m.b[w]), int(m.x['a'][w])
                if at in GROUPS:
                    label, kinds = GROUPS[at]
                    k = ended(kinds, t)
                    if k is None or j1[k] < m.a[w]:
                        put(m.a[w], t, 'jobs: %s (cause not seen)' % label)
                        t = m.a[w]
                    else:
                        put(j1[k], t, 'hand-over: jobs to main thread')
                        put(m.a[w], j1[k], 'jobs: ' + label)      # from the moment the main thread stood still for them
                        t = m.a[w]
                elif at == 0x627CC:
                    k = ended(LISTS, t)
                    if k is None or j1[k] < m.a[w]:
                        put(m.a[w], t, 'main thread waits, cause not seen (627CC)')
                        t = m.a[w]
                    else:
                        put(j1[k], t, 'hand-over: task to main thread')
                        who, t = ('job', k), min(t, j1[k])
                else:
                    put(m.a[w], t, 'main thread waits, short ones')
                    t = m.a[w]
            else:
                k = who[1]
                put(j0[k], t, 'SPU %s, %s' % (jn[k], WHAT.get(jn[k], '')))
                t = min(t, j0[k])
                b = None
                for q in LISTS:                                # who started it: the chain's task that ended just before
                    if q in ends:
                        i = int(np.searchsorted(ends[q][0], t + 15000, 'right')) - 1
                        if i >= 0:
                            c = ends[q][1][i]
                            if c != k and j0[c] < t - 1000 and t - j1[c] < 250000 and (b is None or j1[c] > j1[b]):
                                b = c
                if b is None:
                    who = 'main'
                else:
                    put(j1[b], t, 'hand-over: task to task')
                    who, t = ('job', b), min(t, j1[b])
    frames = sum(hi - lo for lo, hi in blocks)
    total = collections.Counter()
    for u, v, w in path:
        total[w] += v - u
    ms = 1e6 * frames
    dur = np.concatenate([np.diff(flips[lo:hi + 1]) for lo, hi in blocks]) / 1e6
    print('%s: %d frames with jobs recorded, mean %.2f ms, middle %.2f; the path covers %.0f %%' % (a.what, frames, dur.mean(), np.median(dur), 100 * sum(total.values()) / (dur.sum() * 1e6)))
    if a.bands:
        bands(flips, path, blocks, I.spans(e, 'TICK')['t0'].astype(np.int64), a.turn)
    elif not a.long:
        for w, v in total.most_common():
            print('  %5.2f ms a frame  %4.1f %%  %s' % (v / ms, 100 * v / sum(total.values()), w))
    else:
        fr = np.concatenate([np.arange(lo, hi) for lo, hi in blocks])
        d = np.diff(flips)[fr] / 1e6
        rest = d
        group = {'middle': set(fr[(rest >= np.percentile(rest, 40)) & (rest <= np.percentile(rest, 60))].tolist()), 'long': set(fr[rest >= np.percentile(rest, 90)].tolist())}
        c = {k: collections.Counter() for k in group}
        for u, v, w in path:
            i = int(np.searchsorted(flips, u, 'right')) - 1
            while u < v and i + 1 < len(flips):
                y = min(v, flips[i + 1])
                for k, g in group.items():
                    if i in g:
                        c[k][w] += y - u
                u, i = y, i + 1
        print('  ms a frame: %-52s middle   long   more' % '')
        for w in sorted(set(c['middle']) | set(c['long']), key=lambda q: -(c['long'][q] / len(group['long']) - c['middle'][q] / len(group['middle']))):
            x, y = c['middle'][w] / 1e6 / len(group['middle']), c['long'][w] / 1e6 / len(group['long'])
            print('              %-52s %6.2f %6.2f  %+5.2f' % (w, x, y, y - x))
    ln = {k: 0. for k in ('main thread', 'drawing thread', 'recorder', 'card')}
    n = len(flips)
    span = (flips[-1] - flips[0]) / 1e6

    def busy(s):
        q = [(x, y) for x, y in zip(s.a.tolist(), s.b.tolist())]
        q.sort()
        z, f = 0, 0
        for x, y in q:
            if y > f:
                z += y - max(x, f)
                f = y
        return (span - z / 1e6) / n
    ln['main thread'], ln['drawing thread'] = busy(m), busy(draw)
    ln['recorder'] = sum(float((I.spans(e, k)['t1'].astype(np.int64) - I.spans(e, k)['t0'].astype(np.int64)).sum()) for k in ('RECORD', 'SUBMIT', 'PRESENT')) / 1e6 / n
    x, y = I.spans(e, 'GPU_COPIES'), I.spans(e, 'GPU_DRAWS')
    ln['card'] = float(sum((v.astype(np.int64) for v in (x['t1'] - x['t0'], y['t1'] - y['t0'])), start=np.zeros(1))[0]) if False else (float((x['t1'].astype(np.int64) - x['t0'].astype(np.int64)).sum()) + float((y['t1'].astype(np.int64) - y['t0'].astype(np.int64)).sum())) / 1e6 / n
    print('  in reserve, busy ms a frame: ' + ', '.join('%s %.2f' % (k, v) for k, v in ln.items()))


if __name__ == '__main__':
    main()
