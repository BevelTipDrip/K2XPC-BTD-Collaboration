"""How long the physics' programs wait in front of the lines of memory they share: for each line the number of waits, total, and the longest; waits on the same line by the same worker less than 20 us apart are one.  py -3.14 tools/linux/deck/read/locks.py RUN [RUN ..]   from kb/; the runs need --jobs. A PC's run: the whole path of its .waits. Made 2027-01-01."""
import sys, collections, numpy as np
sys.path.insert(0, 'tools')
import k2xjobs as J
K = J.KIND
for n in sys.argv[1:]:
    names, E = J.load(n if n.endswith('.waits') else '../captures/deck/%s.waits' % n); names = list(names); a, b = E['t0'].astype('i8'), E['t1'].astype('i8'); th = E['thread'] if 'thread' in E.dtype.names else E['tid']
    ph = (E['kind'] == K['JOB']) & np.isin(E['name'], [names.index(x) for x in ('elf00', 'elf01', 'elf04') if x in names]); total = (b - a)[ph].sum() / 1e6; w = np.isin(E['kind'], (K['SPU_SPIN'], K['SPU_SLEEP'])); span = (b.max() - a.min()) / 1e9
    per = collections.defaultdict(list)
    for t in np.unique(th[ph]):
        q = ph & (th == t); o = np.argsort(a[q]); A, B = a[q][o], b[q][o]; m = w & (th == t); i = np.searchsorted(A, a[m], 'right') - 1; ok = (i >= 0) & (a[m] < B[np.maximum(i, 0)])
        for line in np.unique(E['a'][m][ok]):
            z = np.flatnonzero(m)[ok]; z = z[E['a'][z] == line]; z = z[np.argsort(a[z])]; s, e = a[z[0]], b[z[0]]
            for x in z[1:]:
                if a[x] - e < 20000: e = max(e, b[x])
                else: per[int(line)].append((e - s, s)); s, e = a[x], b[x]
            per[int(line)].append((e - s, s))
    print('%s: %.0f s, the physics\' jobs %.0f ms in all, %d of them' % (n.split('/')[-1], span, total, ph.sum()))
    for line, v in sorted(per.items(), key=lambda x: -sum(y[0] for y in x[1]))[:5]:
        d = np.array([y[0] for y in v]) / 1e3; print('   line %08X: %6d waits, %7.0f ms (%4.1f %%), median %6.1f us, p90 %6.1f, p99 %7.1f, longest %7.1f; over 1 ms %d' % (line, len(d), d.sum() / 1e3, d.sum() / 10 / total, np.median(d), *np.percentile(d, (90, 99)), d.max(), (d > 1000).sum()))
