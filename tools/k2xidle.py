"""Why the card stands idle: every gap between two batches on the card, and what the later batch was still waiting for at each moment of it. From a KZ_WAITS file (work branch), best with KZ_WAITS_JOBS=1.

    py -3.14 kb/tools/k2xidle.py NAME[:VIEW] [--gap US]      a run of k2xauto.py --jobs; VIEW 0 (first) or 1; gaps under US microseconds are left out (default 5)

A batch goes: the queue thread(s) read commands and draw into it -> CLOSE -> the recorder writes it (RECORD) -> SUBMIT -> the card. Each moment of a gap goes to the first of these that is not yet through:
  handed over, not started    submitted; the card has not begun
  recorder writes it          RECORD and SUBMIT of this batch
  recorder busy or asleep     closed, but the recorder has not begun
  queue draws                 the queue thread is at work on it: the processor is too slow here
  queue waits: <why>          for the commands of an SPU job (QUEUE_JOB), a label (QUEUE_LABEL), the reading thread (QUEUE_STAGE), or there are none (QUEUE_IDLE); split by what runs on the SPU workers and the main thread then
Written 2026-12-25 (gpu-starved). Needs numpy.
"""
import argparse
import collections
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import k2xjobs as J  # noqa: E402

K = J.KIND
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'captures')


def load(what):
    name, _, view = what.partition(':')
    names, e = J.load(os.path.join(ROOT, 'waits', 'auto-%s.waits' % name))
    s = json.load(open(os.path.join(ROOT, 'auto', name + '.json')))['stretches'][int(view or 0)]
    return names, e[(e['t1'] >= s['from']) & (e['t0'] < s['to'])]


def spans(e, kind):
    x = e[e['kind'] == K[kind]]
    return x[np.argsort(x['t0'], kind='stable')]


class Cover:
    """Non-overlapping intervals of one thread; how much of [a, b) they cover."""

    def __init__(self, x):
        o = np.argsort(x['t0'])
        self.a, self.b = x['t0'][o].astype(np.int64), x['t1'][o].astype(np.int64)
        self.m = np.maximum.accumulate(self.b) if len(self.b) else self.b

    def parts(self, a, b):
        i = np.searchsorted(self.m, a, 'right')
        while i < len(self.a) and self.a[i] < b:
            x, y = max(a, self.a[i]), min(b, self.b[i])
            if y > x:
                yield x, y
            i += 1


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('what')
    p.add_argument('--gap', type=float, default=5)
    a = p.parse_args()
    names, e = load(a.what)
    flips = spans(e, 'FLIP')
    n = len(flips)
    dur = np.diff(flips['t0'].astype(np.int64)) / 1e6
    copies, draws = spans(e, 'GPU_COPIES'), spans(e, 'GPU_DRAWS')
    begin = dict(zip(copies['a'].tolist(), copies['t0'].tolist()))
    end = dict(zip(draws['a'].tolist(), draws['t1'].tolist()))
    close = dict(zip(*[spans(e, 'CLOSE')[k].tolist() for k in ('a', 't1')]))
    rec = {int(x['a']): (int(x['t0']), int(x['t1'])) for x in spans(e, 'RECORD')}
    sub = {int(x['a']): (int(x['t0']), int(x['t1'])) for x in spans(e, 'SUBMIT')}
    waits = [(w, Cover(spans(e, k))) for k, w in (('QUEUE_JOB', 'an SPU job has not written its commands'), ('QUEUE_LABEL', 'a label'), ('QUEUE_STAGE', 'the reading thread has nothing for it'), ('QUEUE_IDLE', 'the game has not sent any'), ('GPU_WAIT', 'the card itself'))]
    jobs = spans(e, 'JOB')
    ja, jb, jn = jobs['t0'].astype(np.int64), jobs['t1'].astype(np.int64), jobs['name']
    longest = int((jb - ja).max()) if len(jobs) else 0
    ids = [i for i in sorted(begin) if i in end and i + 1 in begin and i + 1 in rec and i + 1 in close and i + 1 in sub]
    out, by, gaps = collections.Counter(), collections.defaultdict(collections.Counter), []
    busy = sum(end[i] - begin[i] for i in begin if i in end)
    front = 0
    for i in sorted(begin):
        if i not in end:
            continue
        front, last = max(front, end[i]), front
    front = None
    for i in sorted(begin):
        if i not in end:
            continue
        if front is not None and begin[i] - front > a.gap * 1000 and i in rec and i in close and i in sub:
            x, y = front, begin[i]
            gaps.append((y - x) / 1e6)
            marks = [(sub[i][1], y, 'handed over, not started'), (rec[i][0], sub[i][1], 'recorder writes it'), (close[i], rec[i][0], 'recorder busy or asleep')]
            for u, v, w in marks:
                u, v = max(x, u), min(y, v)
                if v > u:
                    out[w] += v - u
            v = min(y, close[i])
            if v > x:
                left = v - x
                for w, c in waits:
                    for s, t in c.parts(x, v):
                        out['queue waits: ' + w] += t - s
                        left -= t - s
                        if len(jobs):
                            k0, k1 = np.searchsorted(ja, s - longest), np.searchsorted(ja, t)
                            run = set()
                            for k in range(k0, k1):
                                if jb[k] > s and ja[k] < t and min(t, jb[k]) - max(s, ja[k]) > .5 * (t - s):
                                    run.add(names[jn[k]])
                            chain = [q for q in ('elf13', 'elf11', 'elf08', 'elf07', 'elf09', 'elf06') if q in run]
                            by[w][' + '.join(chain) if chain else 'none of the draw-list tasks'] += t - s
                out['queue draws'] += max(0, left)
        front = max(front or 0, end[i])
    ms = 1e6 * n
    print('%s: %d frames, middle %.2f ms; card busy %.2f ms a frame, %d batches a frame' % (a.what, n, np.median(dur), busy / ms, round(len(begin) / n)))
    print('idle: %.2f ms a frame in %.1f gaps over %g us (middle %.2f, 90 %% %.2f, longest %.2f ms)' % (sum(gaps) / n, len(gaps) / n, a.gap, np.median(gaps), np.percentile(gaps, 90), max(gaps)))
    for w, v in out.most_common():
        print('  %5.2f ms a frame  %4.1f %%  %s' % (v / ms, 100 * v / sum(out.values()), w))
        for q, z in by.get(w.replace('queue waits: ', ''), collections.Counter()).most_common(6):
            print('        %5.2f  while %s' % (z / ms, q))


if __name__ == '__main__':
    main()
