"""battle.py FILE.waits FROM TO: a stretch of play by frames: the SPU programs' own work a frame (without sleeping and spinning), what the main thread waited for, and how much of a frame it had left. Jobs are recorded in 256 of 1024 frames; only those count for the work."""
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..')); sys.dont_write_bytecode = True
import k2xjobs as J
T = np.dtype([('t0', '<u8'), ('t1', '<u8'), ('bytes', '<u8'), ('kind', '<u4'), ('a', '<u4'), ('b', '<u4'), ('name', '<u4'), ('thread', '<u4'), ('frame', '<u4')])
f, a, b = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
h = open(f, 'rb'); h.read(8); _, nn = struct.unpack('<II', h.read(8)); h.read(8); names = []
for _ in range(nn):
    k, = struct.unpack('<I', h.read(4)); names.append(h.read(k).decode('utf-8', 'replace'))
e = np.memmap(f, T, 'r', offset=h.tell()); fr = np.array(e['frame']); m = (fr >= a) & (fr < b); e = np.array(e[m]); K = J.KIND; ms = (e['t1'].astype(np.int64) - e['t0'].astype(np.int64)) / 1e6
flips = np.sort(e['t0'][e['kind'] == K['FLIP']].astype(np.int64)); d = np.diff(flips) / 1e6; print('%d frames %d-%d: %.2f ms, 99 %% %.1f, longest %.1f, over 20 ms %d' % (len(d), a, b, d.mean(), np.percentile(d, 99), d.max(), (d > 20).sum()))
job = e['kind'] == K['JOB']; n = max(len(np.unique(e['frame'][job])), 1); rest = np.isin(e['kind'], (K['SPU_SLEEP'], K['SPU_SPIN']))
if job.any():
    tot = {}
    order = np.argsort(e['t0'][job], kind='stable'); jb = e[job][order]; w = ms[job][order].copy()
    for th in np.unique(jb['thread']):
        i = np.where(jb['thread'] == th)[0]; r = rest & (e['thread'] == th); s0 = e['t0'][r]; sm = ms[r]
        if len(s0):
            at = np.searchsorted(jb['t0'][i], s0, 'right') - 1; ok = (at >= 0) & (s0 < jb['t1'][i][np.maximum(at, 0)]); np.subtract.at(w, i[at[ok]], sm[ok])
    for x, y in zip(jb['name'], w):
        c = tot.setdefault(int(x), [0, 0.0]); c[0] += 1; c[1] += y
    print('jobs in %d frames, work a frame: %.2f ms in all' % (n, sum(c[1] for c in tot.values()) / n))
    for x, c in sorted(tot.items(), key=lambda q: -q[1][1])[:int(sys.argv[4]) if len(sys.argv) > 4 else 14]:
        print('   %-26s %6.2f ms  %7.1f runs, %.3f ms each' % (names[x][:26] if x < len(names) else x, c[1] / n, c[0] / n, c[1] / c[0]))
w = e['kind'] == K['MAIN_WAIT']; N = len(np.unique(e['frame'])); where = {}
for x, y in zip(e['a'][w], ms[w]):
    c = where.setdefault(int(x), [0, 0.0]); c[0] += 1; c[1] += y
print('the main thread waits %.2f ms of a frame' % (ms[w].sum() / N)); print('   ' + ', '.join('%X %.2f' % (x, c[1] / N) for x, c in sorted(where.items(), key=lambda q: -q[1][1])[:8]))
