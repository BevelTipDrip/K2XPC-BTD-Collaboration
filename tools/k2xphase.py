"""Raw frame times by the time since the last logic tick, and what share of the longest frames each piece of a tick has.

    py -3.14 kb/tools/k2xphase.py NAME[:VIEW] ...        runs of k2xauto.py; VIEW: 0 is the first

A tick comes every 67 ms; with KZ_TICK_SPREAD=16 its second part and its two physics steps come some 16, 32 and 48 ms after it. The first number of "long" is the share of the longest 1 % of all frames, the second of the longest 0.2 %.
A frame is counted by its start: the one in which the tick itself comes begins at 63 to 67 ms. Written 2026-12-25 (card physics-first). Needs numpy.
"""
import csv
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import k2xjobs as J  # noqa: E402

CAPTURES = os.environ.get('K2X_CAPTURES') or os.path.join(HERE, '..', '..', 'captures')
if len(sys.argv) < 2 or sys.argv[1] in ('-h', '--help'):
    sys.exit(__doc__)
for a in sys.argv[1:]:
    n, _, v = a.partition(':')
    names, e = J.load(os.path.join(CAPTURES, 'waits', 'auto-%s.waits' % n))
    s = json.load(open(os.path.join(CAPTURES, 'auto', '%s.json' % n)))['stretches'][int(v or 0)]
    tick = np.sort(e[e['kind'] == J.KIND['TICK']]['t0'].astype(np.int64))
    t = np.array([int(x['t_ns']) for x in csv.DictReader(open(os.path.join(CAPTURES, 'auto', '%s.csv' % n)))])
    t = t[(t >= s['from']) & (t <= s['to'])]
    d, start = np.diff(t) / 1e6, t[:-1]
    since = (start - tick[np.clip(np.searchsorted(tick, start) - 1, 0, None)]) / 1e6
    long1, long02 = d >= np.percentile(d, 99), d >= np.percentile(d, 99.8)
    print('== %s: %d frames, p99 %.2f ms, a tick every %.1f ms' % (a, len(d), np.percentile(d, 99), np.median(np.diff(tick)) / 1e6))
    for b in range(0, 72, 4):
        m = (since >= b) & (since < b + 4)
        if m.sum() > 20:
            print('  %2d to %2d ms: p50 %.2f p90 %.2f p99 %.2f | long: %2.0f %%, %2.0f %%' % (b, b + 4, *np.percentile(d[m], [50, 90, 99]), 100 * long1[m].sum() / long1.sum(), 100 * long02[m].sum() / long02.sum()))
