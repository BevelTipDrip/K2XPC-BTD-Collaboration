"""The SPU programs' own work in the slow stretches of a recording (KZ_WAITS with jobs), without what they sleep or spin for each other:  py -3.14 programs.py FILE.waits [FILE.waits ..]
For each file: the five seconds with the most ray jobs (an explosion), and all other frames of play: ms of work a frame by program, frames over 20 ms, and what the main thread waited."""
import os, struct, sys
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..')); sys.dont_write_bytecode = True
import k2xjobs as J
T = np.dtype([('t0', '<u8'), ('t1', '<u8'), ('bytes', '<u8'), ('kind', '<u4'), ('a', '<u4'), ('b', '<u4'), ('name', '<u4'), ('thread', '<u4'), ('frame', '<u4')])
SLEEP, SPIN = J.KIND['SPU_SLEEP'], J.KIND['SPU_SPIN']
def read(f):
    h = open(f, 'rb'); assert h.read(8) == b'KZWAITS1'; _, nn = struct.unpack('<II', h.read(8)); h.read(8); names = []
    for _ in range(nn): k, = struct.unpack('<I', h.read(4)); names.append(h.read(k).decode('utf-8', 'replace'))
    e = np.memmap(f, T, 'r', offset=h.tell()); return names, e, np.array(e['kind'])
def main(f):
    names, e, k = read(f); ms = lambda q, x: np.array(e[x][q]).astype(np.int64) / 1e6
    fl = np.sort(ms(k == 1, 't0')); d = np.diff(fl); j = k == 25; a, b, nm, th = ms(j, 't0'), ms(j, 't1'), np.array(e['name'][j]), np.array(e['thread'][j]); work = b - a
    for kind in (SLEEP, SPIN):
        s = k == kind; sa, sb, st = ms(s, 't0'), ms(s, 't1'), np.array(e['thread'][s])
        for t in np.unique(st):
            q = np.flatnonzero(th == t)
            if not len(q): continue
            q = q[np.argsort(a[q])]; z = st == t; i = np.searchsorted(a[q], sa[z], 'right') - 1; ok = i >= 0; i, x, y = i[ok], sa[z][ok], sb[z][ok]; inn = x < b[q[i]]
            np.subtract.at(work, q[i[inn]], np.minimum(y, b[q[i]])[inn] - x[inn])
    lo = a.min(); sec = np.arange(max(lo, fl[0]), fl[-1] - 5000, 500.0)
    rays = np.sort(a[nm == names.index('wws04')]) if 'wws04' in names else a; s0 = sec[int(np.argmax(np.searchsorted(rays, sec + 5000) - np.searchsorted(rays, sec)))]     # an explosion: where most ray jobs run
    fr = np.searchsorted(fl, (a + b) / 2) - 1; good = (fr >= 0) & (fr < len(d)); bad = (fl[1:] >= s0) & (fl[1:] < s0 + 5000); rest = (fl[1:] >= lo) & ~bad & (d < 100)
    mw = k == 22; ma, mb = ms(mw, 't0'), ms(mw, 't1'); mf = np.searchsorted(fl, (ma + mb) / 2) - 1; mg = (mf >= 0) & (mf < len(d)); at = np.array(e['a'][mw])
    print('%s: jobs of the last %.0f s; the explosion begins %.0f s before the end' % (os.path.basename(f), (fl[-1] - lo) / 1e3, (fl[-1] - s0) / 1e3))
    for w, what in ((rest, 'else'), (bad, 'explosion')):
        n = w.sum(); W = w[fr.clip(0, len(d) - 1)] & good; v = {names[u]: (work[W & (nm == u)].sum() / n, (W & (nm == u)).sum() / n) for u in np.unique(nm)}; M = mg & w[mf.clip(0, len(d) - 1)]
        print('  %-9s %5d frames, %4d over 20 ms, longest %5.1f | all SPU work %5.1f ms a frame | main thread waits for physics %.1f, job lists %.1f, the frame before %.1f' % (what, n, (d[w] > 20).sum(), d[w].max(), sum(x[0] for x in v.values()),
              *[(mb - ma)[M & (at == p)].sum() / n for p in (0x4FBEB8, 0x622C0, 0x48B18)]))
        print('            ' + ', '.join('%s %s %.2f (%.0f)' % (p, J.PROGRAMS.get(p, ''), *x) for p, x in sorted(v.items(), key=lambda x: -x[1][0])[:9]))
for f in sys.argv[1:]: main(f)
