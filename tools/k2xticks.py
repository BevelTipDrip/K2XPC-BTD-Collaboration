"""Where the main thread is inside the longest logic ticks, from a session of "k2xplay.py --ticks".

  py -3.14 kb/tools/k2xticks.py [NAME-ticks.txt] [ms]     the newest one; ticks from that length on (default 8) against ordinary ones

The samples: about every 0.1 ms inside a tick, the game's functions on the call path. Times are with all that a function calls."""
import bisect, collections, glob, os, re, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); WORK = os.path.dirname(os.path.dirname(HERE)); ROOT = os.path.join(WORK, 'captures')
def functions():
    a = []
    for p in glob.glob(os.path.join(WORK, 'K2XPC-upstream', 'generated', 'ppu', 'ppu_*.cpp')):
        a += [int(m[1], 16) for m in re.finditer(r'^PPU_FUNC\((?:sub|orig)_([0-9A-F]{8})\)', open(p, errors='ignore').read(), re.M)]
    return sorted(set(a))
def main():
    given = [x for x in sys.argv[1:] if not re.fullmatch(r'[\d.]+', x)]; least = next((float(x) for x in sys.argv[1:] if re.fullmatch(r'[\d.]+', x)), 8.)
    f = given[0] if given else max(glob.glob(os.path.join(ROOT, 'stacks', '*-ticks.txt')), key=os.path.getmtime)
    A = functions(); fn = lambda x: A[max(bisect.bisect_right(A, x) - 1, 0)]
    lines = [l for l in open(f).read().split('\n')[1:] if l]; T = [tuple(map(int, l.split())) for l in open(f + '.ticks')]
    name = os.path.basename(f)[:-len('-ticks.txt')]; flips = os.path.join(ROOT, 'frames', name + '.flips'); zero = int(np.fromfile(flips, '<u8')[0]) if os.path.exists(flips) else T[0][0]
    took = np.array([t[1] for t in T]) / 1e6; print('%s: %d ticks, middle %.2f ms, 99 %% %.2f, longest %.2f; from %g ms on: %d' % (name, len(T), np.median(took), np.percentile(took, 99), took.max(), least, (took >= least).sum()))
    at, big, usual = 0, [], []
    for t, took1, kept in T:
        part = lines[at:at + kept]; at += kept
        if not kept: continue
        inc, own, seen = collections.Counter(), collections.Counter(), 0
        ph = [int(l.split(None, 1)[0]) for l in part] + [took1]
        for i, l in enumerate(part):
            w = min(ph[i + 1] - ph[i], 400000) / 1e6; way = list(dict.fromkeys(fn(int(x, 16)) for x in l.split()[2:])); seen += w
            for x in way: inc[x] += w
            if way: own[way[0]] += w
        (big if took1 / 1e6 >= least else usual).append(((t - zero) / 1e9, took1 / 1e6, inc, own)) if took1 / 1e6 >= least or took1 / 1e6 < 5 else None
    if not big: return print('none that long')
    for s, ms, inc, own in big: print('  second %.1f: %.1f ms; most in: %s' % (s, ms, ', '.join('%06X %.1f' % k for k in inc.most_common(14))))
    mean = lambda G, i: collections.Counter({k: v / len(G) for g in G for k, v in ()} ) if not G else sum((g[i] for g in G), collections.Counter())
    X, Y = mean(usual, 2), mean(big, 2); OX, OY = mean(usual, 3), mean(big, 3); nu, nb = max(len(usual), 1), len(big)
    print('on the call path (ms a tick):  ordinary (%d)   long (%d)     more | itself: ordinary   long' % (len(usual), nb))
    for k in sorted(Y, key=lambda k: -(Y[k] / nb - X[k] / nu))[:45]: print('  %06X %27.2f %10.2f %+9.2f | %13.2f %7.2f' % (k, X[k] / nu, Y[k] / nb, Y[k] / nb - X[k] / nu, OX[k] / nu, OY[k] / nb))
main()
