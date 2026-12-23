"""What the engine's draw-list tasks read and write, and which of them need each other: a KZ_WAITS file made with KZ_WAITS_TOUCH=1.

    py -3.14 kb/tools/k2xtouch.py <file.waits> [--pages PROGRAM PROGRAM]

The tasks of a frame run in a chain: elf13 (visible surfaces) -> elf11 -> elf07, elf07, elf08 (draw lists) -> elf09 (lights), elf13
again (for the shadow maps) -> elf06 (shadow map draw lists). The file has every transfer of them in 4 of 128 frames (audit.h: TOUCH,
TOUCH_RUN; card task-footprint). An SPU program reaches main memory by transfers only, so this is all they share. Printed, over
the complete chains: for each pair how many bytes the later one reads that the earlier one wrote (needs it), writes that the
earlier one reads, and both write (could not run beside it); and the lines several of them change by conditional stores
(counters, allocators: read them one by one). --pages: where two programs meet, by 4 KB page.
Written 2026-12-23 (gpu-half-busy-uneven-frames). Needs numpy.
"""
import collections
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
import k2xjobs as K  # noqa: E402

ORDER = ['elf13 first', 'elf11', 'elf07', 'elf08', 'elf09', 'elf13 again', 'elf06']


def merged(a, n):
    """Ranges [a, a + n) as sorted, disjoint begins and ends."""
    if not len(a):
        return np.empty(0, np.int64), np.empty(0, np.int64)
    o = np.argsort(a, kind='stable')
    a, e = a[o], np.maximum.accumulate((a + n)[o])
    new = np.r_[True, a[1:] > e[:-1]]
    return a[new], e[np.r_[np.flatnonzero(new)[1:] - 1, len(a) - 1]]


def common(x, y):
    """The parts that two such lists share."""
    (a0, a1), (b0, b1) = x, y
    if not len(a0) or not len(b0):
        return []
    lo, hi = np.searchsorted(b1, a0, 'right'), np.searchsorted(b0, a1, 'left')
    out = []
    for i in np.flatnonzero(hi > lo):
        for j in range(lo[i], hi[i]):
            out.append((max(int(a0[i]), int(b0[j])), min(int(a1[i]), int(b1[j]))))
    return out


def chains(names, e):
    """Complete chains: lists of (label, run number, begin, end, touches by kind)."""
    k = K.KIND
    runs, t = e[e['kind'] == k['TOUCH_RUN']], e[e['kind'] == k['TOUCH']]
    runs = runs[np.argsort(runs['t0'], kind='stable')]
    number = t['b'].astype(np.int64) >> 3
    o = np.argsort(number, kind='stable')
    t, number = t[o], number[o]
    out, cur, before = [], None, None
    for r in runs:
        name = names[int(r['name'])]
        if name == 'elf13' and (before in (None, 'elf06') or cur is None):
            cur = []
            out.append(cur)
        before = name
        if cur is None:
            continue
        label = name if name != 'elf13' else 'elf13 first' if not cur else 'elf13 again'
        i, j = np.searchsorted(number, [int(r['a']), int(r['a']) + 1])
        z = t[i:j]
        a, n, how = z['a'].astype(np.int64), z['bytes'].astype(np.int64), z['b'].astype(np.int64) & 7
        cur.append((label, int(r['a']), int(r['t0']), int(r['t1']), {'read': (a[how == 0], n[how == 0]), 'write': (a[(how == 1) | (how == 4)], n[(how == 1) | (how == 4)]), 'line': a[how == 2], 'stored': a[how == 3]}))
    # whole: every program there, and no long hole (the recording stops after four frames)
    return [c for c in out if {'elf08', 'elf09', 'elf06', 'elf13 again'} <= {x[0] for x in c} and all(b[2] - a[3] < 3e6 for a, b in zip(c, c[1:]))]


def per_label(c):
    d = {}
    for label in {x[0] for x in c}:
        parts = [x[4] for x in c if x[0] == label]
        d[label] = {q: merged(np.concatenate([p[q][0] for p in parts]), np.concatenate([p[q][1] for p in parts])) for q in ('read', 'write')}
        d[label]['line'] = set(np.concatenate([p['line'] for p in parts]).tolist())
        d[label]['stored'] = set(np.concatenate([p['stored'] for p in parts]).tolist())
    return d


def main():
    names, e = K.load(sys.argv[1])
    cs = chains(names, e)
    if not cs:
        sys.exit('no complete chain in this file (KZ_WAITS_TOUCH=1?)')
    P = [per_label(c) for c in cs]
    size = lambda s: int((s[1] - s[0]).sum())
    print('%d complete chains, %.0f runs each' % (len(cs), np.mean([len(c) for c in cs])))
    for l in ORDER:
        h = [p[l] for p in P if l in p]
        if h:
            print('  %-12s reads %8.1f KB, writes %8.1f KB a chain; lines it changes on a condition: %.1f' % (l, np.mean([size(x['read']) for x in h]) / 1024, np.mean([size(x['write']) for x in h]) / 1024, np.mean([len(x['stored']) for x in h])))
    print('\nlater | earlier: bytes a chain (chains with any)   it reads what the other wrote | it writes what the other reads | both write')
    for i, b in enumerate(ORDER):
        for a in ORDER[:i]:
            both = [(p[a], p[b]) for p in P if a in p and b in p]
            if not both:
                continue
            row = []
            for x, y in (('write', 'read'), ('read', 'write'), ('write', 'write')):
                v = [sum(t - s for s, t in common(p[x], q[y])) for p, q in both]
                row.append('%8.0f (%3.0f %%)' % (np.mean(v), 100 * np.mean([w > 0 for w in v])))
            print('  %-12s %-12s %s' % (b, a, ' | '.join(row)))
    print('\nlines changed on a condition by more than one of them (share of chains):')
    c = collections.Counter()
    for p in P:
        who = collections.defaultdict(set)
        for l, x in p.items():
            for a in x['stored']:
                who[a].add(l)
        for a, w in who.items():
            for other, x in p.items():
                if a in x['line']:
                    w.add(other + ' (reads)') if other not in w else None
            if len(w) > 1:
                c[(a, ', '.join(sorted(w)))] += 1
    for (a, w), n in c.most_common(30):
        print('  %08X  %3.0f %%  %s' % (a, 100 * n / len(P), w))
    if '--pages' in sys.argv:
        i = sys.argv.index('--pages')
        one, two = sys.argv[i + 1].replace('_', ' '), sys.argv[i + 2].replace('_', ' ')
        print('\nwhere %s and %s meet, by 4 KB page: chains, bytes, the first place' % (one, two))
        for x, y, text in (('write', 'read', '%s reads what %s wrote' % (two, one)), ('read', 'write', '%s writes what %s reads' % (two, one)), ('write', 'write', 'both write')):
            pages = collections.defaultdict(lambda: [0, 0, 0])
            for p in P:
                if one in p and two in p:
                    seen = set()
                    for s, t in common(p[one][x], p[two][y]):
                        q = pages[s >> 12]
                        q[0] += (s >> 12) not in seen
                        seen.add(s >> 12)
                        q[1] += t - s
                        q[2] = q[2] or s
            print('  ' + text + ': ' + ('nowhere' if not pages else '%d pages' % len(pages)))
            for g, (n, b, s) in sorted(pages.items(), key=lambda v: -v[1][0])[:16]:
                print('    %05X000  %4d  %8.0f  %08X' % (g, n, b / n, s))


if __name__ == '__main__':
    main()
