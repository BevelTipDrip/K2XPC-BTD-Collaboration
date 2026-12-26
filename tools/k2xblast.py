"""An explosion in a run of the test script: when, how bad, and what the SPU programs do in it.

    K2X_RECORD=1 py -3.14 kb/tools/k2xauto.py run NAME --views route/blast --jobs --set ...,KZ_WAITS_JOBS=2,KZ_WAITS_LAST=900
    py -3.14 kb/tools/k2xblast.py NAME ...

It is found by its rays: the frames with more than 500 rays in the particles' ray jobs (the counter RAY_CASTS), in quiet play it is some 100. Written 2026-12-26. Needs numpy and a recording (KZ_WAITS).
"""
import collections
import json
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import k2xwaits as Q  # noqa: E402

CAP = os.path.join(HERE, '..', '..', 'captures')
T = np.dtype([('t0', '<u8'), ('t1', '<u8'), ('bytes', '<u8'), ('kind', '<u4'), ('a', '<u4'), ('b', '<u4'), ('name', '<u4'), ('thread', '<u4'), ('frame', '<u4')])
C = {c: 64 + i for i, c in enumerate(Q.COUNTERS)}


def load(name):
    path = name if os.path.exists(name) else os.path.join(CAP, 'waits', 'auto-%s.waits' % name)
    head = open(path, 'rb').read(1 << 20)
    at, names = 24, []
    for _ in range(struct.unpack_from('<I', head, 12)[0]):
        k, = struct.unpack_from('<I', head, at)
        names.append(head[at + 4:at + 4 + k].decode('utf-8', 'replace'))
        at += 4 + k
    return np.memmap(path, T, mode='r', offset=at), names


def show(name):
    e, names = load(name)
    kind = np.asarray(e['kind'])
    flips = np.sort(np.asarray(e['t0'][kind == Q.K['FLIP']]).astype(np.int64))
    rays = e[kind == C['RAY_CASTS']]
    per = np.bincount(np.clip(np.searchsorted(flips, rays['t0'].astype(np.int64)) - 1, 0, len(flips)), weights=rays['a'], minlength=len(flips))
    smooth = np.convolve(per, np.ones(8) / 8, 'same')
    hot = np.where(smooth > 500)[0]
    if not len(hot):
        print('%s: no explosion (at most %.0f rays a frame)' % (name, smooth.max()))
        return
    groups = np.split(hot, np.where(np.diff(hot) > 120)[0] + 1)
    g = max(groups, key=len)
    a, b = int(g[0]), min(int(g[-1]) + 1, len(flips) - 1)
    print('%s: %d explosion(s); the longest: frames %d to %d, %.2f s, %.1f s after the first frame' % (name, len(groups), a, b, (flips[b] - flips[a]) / 1e9, (flips[a] - flips[0]) / 1e9))
    cols = []
    for what, i, j in (('before', max(a - 700, 0), max(a - 40, 1)), ('explosion', a, b)):
        lo, hi, n = flips[i], flips[j], j - i
        q = e[(e['t0'] >= lo) & (e['t0'] < hi)]
        d = np.diff(flips[i:j + 1]) / 1e6
        jobs = q[q['kind'] == Q.K['JOB']]
        ms, runs = collections.Counter(), collections.Counter()
        for x, dt in zip(jobs['name'].tolist(), ((jobs['t1'].astype(np.int64) - jobs['t0'].astype(np.int64)) / 1e6).tolist()):
            ms[names[x]] += dt
            runs[names[x]] += 1
        w = q[q['kind'] == Q.K['MAIN_WAIT']]
        wait = ((w['t1'].astype(np.int64) - w['t0'].astype(np.int64)) / 1e6)[np.isin(w['a'], [0x622C0, 0x627CC])].sum() / n
        num = {c: q[q['kind'] == C[c]]['a'].sum() / n for c in ('RAY_CASTS', 'RAYS_KNOWN', 'RAYS_FREE')}
        print('  %-9s %4d frames: average %.2f ms, 1 %% low %.0f, longest %.1f ms | rays %.0f, known %.0f, free %.0f | main thread waits for jobs %.2f ms | all jobs %.1f worker-ms'
              % (what, n, d.mean(), 1000 / np.percentile(d, 99), d.max(), num['RAY_CASTS'], num['RAYS_KNOWN'], num['RAYS_FREE'], wait, sum(ms.values()) / n))
        cols.append({x: (v / n, runs[x] / n) for x, v in ms.items()})
    for x in sorted(set(cols[0]) | set(cols[1]), key=lambda x: -cols[1].get(x, (0, 0))[0])[:9]:
        print('    %-8s %s' % (x, '   ->  '.join('%6.2f ms (%5.1f)' % c.get(x, (0, 0)) for c in cols)))


if __name__ == '__main__':
    if len(sys.argv) < 2 or sys.argv[1].startswith('-'):
        sys.exit(__doc__)
    for n in sys.argv[1:]:
        show(n)
