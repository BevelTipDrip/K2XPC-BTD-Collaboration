"""The draw-list tasks of a typical frame on one line of time, and what each SPU program costs a frame.

    py -3.14 kb/tools/k2xchain.py NAME[:VIEW] ...        runs of k2xauto.py --jobs; VIEW: 0 is the first

First each task's start and end after the first one of its chain (medians): a task that starts when another ends has waited for it, or for a free worker. That is how the limit of five tasks was found (card task-slots).
Then the worker-milliseconds a frame of every program, with the number of its runs: how the rays for the sounds were found (card sound-rays). Written 2026-12-25. Needs numpy.
"""
import collections
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import k2xjobs as J  # noqa: E402

LISTS = ('elf13', 'elf11', 'elf08', 'elf07', 'elf09', 'elf06')
CAPTURES = os.environ.get('K2X_CAPTURES') or os.path.join(HERE, '..', '..', 'captures')
if len(sys.argv) < 2 or sys.argv[1] in ('-h', '--help'):
    sys.exit(__doc__)
for a in sys.argv[1:]:
    n, _, v = a.partition(':')
    names, e = J.load(os.path.join(CAPTURES, 'waits', 'auto-%s.waits' % n))
    s = json.load(open(os.path.join(CAPTURES, 'auto', '%s.json' % n)))['stretches'][int(v or 0)]
    nm = np.array(names)
    x = e[(e['t1'] >= s['from']) & (e['t0'] < s['to']) & (e['kind'] == J.KIND['JOB'])]
    p = nm[x['name']]
    d = (x['t1'] - x['t0']).astype(float) / 1e6
    frames = len(np.unique(x['frame']))
    if not frames:
        print(a, 'has no jobs recorded: k2xauto.py --jobs')
        continue
    m = np.isin(p, LISTS)
    y, q = x[m], p[m]
    o = np.argsort(y['t0'])
    y, q = y[o], q[o]
    t0, t1 = y['t0'].astype(np.int64) / 1e6, y['t1'].astype(np.int64) / 1e6
    end = np.maximum.accumulate(t1)
    begin = [i for i in range(1, len(y)) if q[i] == 'elf13' and t0[i] > end[i - 1] + .3]      # none of them has run for 0.3 ms
    runs = collections.defaultdict(list)
    for i, j in zip(begin, begin[1:]):
        c = collections.Counter()
        for k in range(i, j):
            c[q[k]] += 1
            runs[q[k], c[q[k]]].append((t0[k] - t0[i], t1[k] - t0[i]))
        runs['all', 1].append((0, end[j - 1] - t0[i]))
    chains = max(len(begin) - 1, 1)
    print('== %s: %d frames, %d chains' % (a, frames, chains))
    for (w, i), z in sorted(runs.items(), key=lambda r: np.median([b[0] for b in r[1]])):
        if len(z) > chains * .3:
            z = np.array(z)
            print('  %-5s #%d  in %3.0f %% | %.2f to %.2f ms (90 %%: %.2f)' % (w, i, 100 * len(z) / chains, np.median(z[:, 0]), np.median(z[:, 1]), np.percentile(z[:, 1], 90)))
    print('  all SPU work %.1f worker-ms a frame:' % (d.sum() / frames), ', '.join('%s %.2f (%.0f)' % (w, t, c) for t, w, c in sorted(((d[p == w].sum() / frames, w, (p == w).sum() / frames) for w in np.unique(p)), reverse=True)[:16]))
