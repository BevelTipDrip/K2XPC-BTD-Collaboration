"""The single long frames of a run of k2xdeck.py with --jobs: what the main thread did in each.  py -3.14 longones.py RUN [ms]     (game's own frames over so many ms, 19 unless given; only inside of the views)"""
import json, os, struct, sys
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..')); sys.dont_write_bytecode = True
import k2xjobs as J, k2xwaits as W
T = np.dtype([('t0', '<u8'), ('t1', '<u8'), ('bytes', '<u8'), ('kind', '<u4'), ('a', '<u4'), ('b', '<u4'), ('name', '<u4'), ('thread', '<u4'), ('frame', '<u4')])
n, least = sys.argv[1], float(sys.argv[2]) if len(sys.argv) > 2 else 19
h = open('../captures/deck/%s.waits' % n, 'rb'); h.read(8); _, nn = struct.unpack('<II', h.read(8)); h.read(8); names = []
for _ in range(nn): k, = struct.unpack('<I', h.read(4)); names.append(h.read(k).decode('utf-8', 'replace'))
e = np.memmap(h.name, T, 'r', offset=h.tell()); k = np.array(e['kind']); t0 = np.array(e['t0']).astype(np.int64) / 1e6; t1 = np.array(e['t1']).astype(np.int64) / 1e6
K = {v: x for x, v in J.KIND.items()}; mw = J.KIND['MAIN_WAIT']; main = np.bincount(np.array(e['thread'][k == mw])).argmax()
fl = np.sort(t0[k == 1]); d = np.diff(fl); th = np.array(e['thread'])
for s in json.load(open('../captures/deck/%s.json' % n))['stretches']:
    a, b = s['from'] / 1e6, s['to'] / 1e6; w = np.flatnonzero((fl[1:] > a) & (fl[1:] < b) & (d > least)); print('%s %s: %d frames over %.0f ms of %d' % (n, s['view'], len(w), least, ((fl > a) & (fl < b)).sum()))
    for i in w[:14]:
        lo, hi = fl[i], fl[i + 1]; m = (t1 > lo) & (t0 < hi) & (k > 1) & (k < 64); g = {}
        for q in np.flatnonzero(m & (th == main)): key = K.get(int(k[q]), str(k[q])) + (' %X' % e['a'][q] if k[q] == mw else ''); g[key] = g.get(key, 0) + min(t1[q], hi) - max(t0[q], lo)
        o = {}
        for q in np.flatnonzero(m & (th != main) & ((t1 - t0) > 3) & (k != 25) & (k != 26) & (k != 29)): key = K.get(int(k[q]), str(k[q])) + ' ' + (names[e['name'][q]] if e['name'][q] < len(names) else '')[:24]; o[key] = max(o.get(key, 0), min(t1[q], hi) - max(t0[q], lo))
        jb = m & (k == 25); js = {}
        for q in np.flatnonzero(jb & (t1 - t0 > 1.5)): p = names[e['name'][q]]; js[p] = js.get(p, 0) + t1[q] - t0[q]
        print('  at %5.1f s: %4.1f ms | main waits: %s | others, longest: %s | long jobs: %s' % ((hi - a) / 1e3, d[i], ', '.join('%s %.1f' % x for x in sorted(g.items(), key=lambda x: -x[1])[:4] if x[1] > .3) or '-', ', '.join('%s %.1f' % x for x in sorted(o.items(), key=lambda x: -x[1])[:4]) or '-', ', '.join('%s %s %.1f' % (p, J.PROGRAMS.get(p, ''), x) for p, x in sorted(js.items(), key=lambda x: -x[1])[:3]) or '-'))
