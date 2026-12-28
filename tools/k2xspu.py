"""What each SPU program costs a frame, from a recording with every job (k2xauto.py --jobs, k2xdeck.py --jobs): worker time, runs, the middle and the longest ones, and how much of the frame it runs alone.

    py -3.14 kb/tools/k2xspu.py NAME [--deck] [--top 18]       NAME: <captures>/waits/auto-NAME.waits and auto/NAME.json, or <captures>/deck/NAME.*

'held up': each moment of a frame in which SPU work runs is shared out among the programs running then, so one that runs alone counts fully: what the frame would lose first. Names of the programs: upstream's docs/SPURS.md.
Written 2026-12-28 for the Steam Deck."""
import argparse
import json
import os
import sys

import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import k2xblast as B  # noqa: E402
import k2xwaits as Q  # noqa: E402

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument('name')
ap.add_argument('--deck', action='store_true')
ap.add_argument('--top', type=int, default=18)
a = ap.parse_args()
CAP = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'captures')
path, js = (os.path.join(CAP, 'deck', a.name + '.waits'), os.path.join(CAP, 'deck', a.name + '.json')) if a.deck else (a.name, os.path.join(CAP, 'auto', a.name + '.json'))
e, names = B.load(path)
kind = np.asarray(e['kind'])
flips = np.sort(np.asarray(e['t0'][kind == Q.K['FLIP']]).astype(np.int64))
J = e[kind == Q.K['JOB']]
t0, t1 = J['t0'].astype(np.int64), J['t1'].astype(np.int64)
which = np.asarray(J['name'])
for s in json.load(open(js, encoding='utf-8'))['stretches']:
    q = (t0 >= s['from']) & (t0 < s['to'])
    if q.sum() < 1000:
        print(s['view'], 'nothing recorded')
        continue
    begins = np.sort(t0[q])                                    # jobs are recorded in 256 of every 1024 frames: only those stretches count
    cuts = np.flatnonzero(np.diff(begins) > 200 * 10**6)
    parts = [(x, y) for x, y in zip(np.concatenate([[begins[0]], begins[cuts + 1]]), np.concatenate([begins[cuts], [begins[-1]]])) if ((flips >= x) & (flips < y)).sum() > 20]
    n, long = sum(((flips >= x) & (flips < y)).sum() for x, y in parts), sum(y - x for x, y in parts)
    q &= np.any([(t0 >= x) & (t0 < y) for x, y in parts], axis=0)
    T0, T1, W = t0[q], t1[q], which[q]
    edges = np.concatenate([T0, T1])
    order = np.argsort(edges, kind='stable')
    step = np.concatenate([np.ones(len(T0), int), -np.ones(len(T1), int)])[order]
    at, running = edges[order], np.cumsum(step)
    span = np.diff(at)
    span[span > 200 * 10**6] = 0
    share = np.concatenate([[0], np.cumsum(np.where(running[:-1] > 0, span / np.maximum(running[:-1], 1), 0))])
    held = np.interp(T1, at, share) - np.interp(T0, at, share)
    alone = [span[running[:-1] == k].sum() / 1e6 / n for k in range(0, 8)]
    dt = (T1 - T0) / 1e6
    print('%s: %d frames of %.1f ms; SPU work %.1f ms a frame; none running %.1f ms, one %.1f, two %.1f, three %.1f, four and more %.1f' % (s['view'], n, long / 1e6 / n, dt.sum() / n, alone[0], alone[1], alone[2], alone[3], sum(alone[4:])))
    rows = []
    for k in np.unique(W):
        w = W == k
        rows.append((dt[w].sum() / n, held[w].sum() / 1e6 / n, w.sum() / n, np.median(dt[w]) * 1e3, np.percentile(dt[w], 99) * 1e3, names[k] if k < len(names) else str(k)))
    for r in sorted(rows, reverse=True)[:a.top]:
        print('   %-10s %5.2f ms of work, held up %5.2f ms, %6.1f runs, middle %6.0f us, 99 %% %6.0f us' % (r[5], *r[:5]))
