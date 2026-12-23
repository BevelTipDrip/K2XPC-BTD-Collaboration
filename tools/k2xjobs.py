"""SPU jobs in a KZ_WAITS file made with KZ_WAITS_JOBS=1: which jobs the engine's round waits for, and why they take long.

    py -3.14 kb/tools/k2xjobs.py <file.waits> [--from FLIP] [--to FLIP] [--round N]

Jobs are recorded in 256 of every 1024 frames, vertex hashes (KZ_WAITS_HASH=1) in 128 others; the first line compares the
frame times with and without recording. A round is the main thread's (update 1.29): from seeing all jobs done (its wait at
0627CC ends) over arriving at its wait for the end-of-frame label (048B18) and the commands of the second drawing pass
(the queue's wait at xxxx60DC ends) to all jobs done again. The longest 10 % of rounds beside the middle ones (40-60 %):
- each part's length, and per part how many workers run jobs, and how long none, one, or two do;
- 'holds up the round', by program: each moment is shared out among the jobs running then, so that a job alone counts
  fully and one of six a sixth: the sum over all programs plus 'nothing runs' is the length of the round;
- where that goes for a program: more runs, or longer ones; cycles against wall time (below about 95 %: the thread lost
  its processor), time asleep or spinning on a line inside it, both halves of a core busy;
- workers: sleeping, waking (from the bell to running), waiting for the lock, inside a workload without a job;
- the last job of each round, and who raised its workload's ready count;
- vertices: how much was sent before unchanged, by address range.
--round N: one round's jobs in order. Program names: upstream's docs/SPURS.md.
Written 2026-12-22 (work item gpu-half-busy-uneven-frames). Needs numpy.
"""
import argparse
import collections
import sys

import numpy as np

sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__)))
import k2xwaits as W  # noqa: E402

KIND = dict(W.K, JOB=25, MODULE=26, READY=27, KICK=28, WORKER_SLEEP=29, WORKER_LOCK=30, SPU_SPIN=31, VERTICES=32)
PROGRAMS = {
    'wws00': 'decals', 'wws01': 'particle vertices', 'wws02': 'particle update', 'wws03': 'particle manager', 'wws04': 'ray casts',
    'wws05': 'light probes', 'wws23': 'skinning', 'wws24': 'animation', 'wws27': 'sound', 'elf00': 'physics integrate',
    'elf01': 'physics collide', 'elf02': 'physics queries', 'elf04': 'kd-tree', 'elf05': 'inflate', 'elf06': 'draw lists: shadow maps',
    'elf07': 'draw lists: forward', 'elf08': 'draw lists: geometry', 'elf09': 'draw lists: lights', 'elf11': 'draw list scheduler',
    'elf12': 'kd-tree 2', 'elf13': 'visibility (portal zones)', 'elf14': 'AI cover', 'elf15': 'AI threats', 'elf16': 'AI terrain',
    'elf17': 'AI obstacles', 'elf18': 'AI line of fire', 'elf19': 'sound', 'elf20': 'sound', 'elf21': 'sound', 'elf22': 'sound'}
T = np.dtype([('t0', '<u8'), ('t1', '<u8'), ('bytes', '<u8'), ('kind', '<u4'), ('a', '<u4'), ('b', '<u4'), ('name', '<u4'), ('thread', '<u4'), ('frame', '<u4')])


def load(path):
    with open(path, 'rb') as f:
        head = f.read(24)
        if head[:8] != b'KZWAITS1' or int.from_bytes(head[8:12], 'little') != T.itemsize:
            raise SystemExit('not a KZ_WAITS file this reader knows: %s' % path)
        names = []
        for _ in range(int.from_bytes(head[12:16], 'little')):
            names.append(f.read(int.from_bytes(f.read(4), 'little')).decode('utf-8', 'replace'))
        e = np.fromfile(f, T, int.from_bytes(head[16:24], 'little'))
    return names, e[e['kind'] > 0]


def rows(e, gap):  # events of one place joined to one wait
    out = []
    for a, b in zip(e['t0'].tolist(), e['t1'].tolist()):
        if out and a - out[-1][1] < gap:
            out[-1][1] = b
        else:
            out.append([a, b])
    return out


def share(jobs, a, b):  # {program: ns}, None: nothing runs; and ns by number running
    pts, by, count = [], collections.Counter(), collections.Counter()
    for s, t, p in jobs:
        s, t = max(s, a), min(t, b)
        if t > s:
            pts += [(s, 1, p), (t, 0, p)]
    pts.sort()
    live, n, last = collections.Counter(), 0, a
    for x, up, p in pts:
        d = x - last
        if d:
            count[n] += d
            if n:
                for q, c in live.items():
                    if c:
                        by[q] += d * c / n
            else:
                by[None] += d
        last = x
        live[p] += 1 if up else -1
        n += 1 if up else -1
    by[None] += b - last
    count[0] += b - last
    return by, count


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('file')
    ap.add_argument('--from', dest='lo', type=int, default=0)
    ap.add_argument('--to', dest='hi', type=int, default=1 << 31)
    ap.add_argument('--round', type=int)
    a = ap.parse_args()
    names, e = load(a.file)
    e = e[np.argsort(e['t0'], kind='stable')]
    f = e[(e['kind'] == KIND['FLIP']) & (e['a'] >= a.lo) & (e['a'] <= a.hi)]
    if len(f) < 50:
        raise SystemExit('%d flips in that range' % len(f))
    e = e[(e['t1'] >= f['t0'][0]) & (e['t0'] <= f['t0'][-1])]
    of = {k: e[e['kind'] == v] for k, v in KIND.items()}
    ft, at = np.diff(f['t0'].astype('i8')) / 1e6, f['a'][1:] & 1023
    for label, sel in (('jobs recorded', (at > 2) & (at < 256)), ('vertices hashed', (at > 514) & (at < 640)), ('neither', ((at > 260) & (at < 512)) | (at > 644))):
        x = ft[sel]
        if len(x) > 20:
            print('%-16s %5d frames: p50 %.2f, p99 %.2f ms' % (label, len(x), np.percentile(x, 50), np.percentile(x, 99)))

    label = lambda p: '%s %s' % (p, PROGRAMS.get(p, ''))
    jobs = of['JOB']
    if len(jobs):
        J = [(s, t, names[n]) for s, t, n in zip(jobs['t0'].tolist(), jobs['t1'].tolist(), jobs['name'].tolist())]
        js = np.array([j[0] for j in J])
        m = of['MAIN_WAIT']
        done, wait = rows(m[m['a'] == 0x627CC], 300000), rows(m[m['a'] == 0x48B18], 200000)
        q = of['QUEUE_JOB']
        cmd = np.sort(q['t1'][np.isin(q['a'] & 0x3FFFF, (0x160DC, 0x26580))])
        wb, R = [w[0] for w in wait], []
        flips, number = f['t0'], f['a']
        for g, h in zip(done, done[1:]):
            i = np.searchsorted(flips, g[1])
            if h[1] - g[1] > 14e6 or i >= len(flips) or not 3 < (number[i] & 1023) < 252:
                continue
            k = [x for x in wb[np.searchsorted(wb, g[1]):][:3] if x < h[0]]
            c = np.searchsorted(cmd, k[0]) if len(k) == 1 else len(cmd)
            if c < len(cmd) and cmd[c] < h[1]:
                R.append((g[1], k[0], int(cmd[c]), h[1]))
        if len(R) < 20:
            raise SystemExit('%d whole rounds with jobs' % len(R))
        R.sort(key=lambda r: r[3] - r[0])
        L, M = R[-max(1, len(R) // 10):], R[int(len(R) * .4):int(len(R) * .6)]
        inside = lambda x, y: J[max(0, np.searchsorted(js, x - 9000000)):np.searchsorted(js, y)]
        print('\n%d rounds with jobs; longest 10 %%: %.2f ms, middle: %.2f ms' % (len(R), np.mean([r[3] - r[0] for r in L]) / 1e6, np.mean([r[3] - r[0] for r in M]) / 1e6))
        if a.round is not None:
            r = R[a.round]
            for s, t, p in sorted(inside(r[0], r[3])):
                if t > r[0]:
                    print('  %7.3f %7.3f ms %s' % ((s - r[0]) / 1e6, (t - s) / 1e6, label(p)))
            return
        parts = (('1 main thread alone', 0, 1), ('2 to the second pass', 1, 2), ('3 to all jobs done', 2, 3), ('whole round', 0, 3))
        for title, x, y in parts:
            res = []
            for S in (L, M):
                by, cnt = collections.Counter(), collections.Counter()
                for r in S:
                    p, c = share(inside(r[x], r[y]), r[x], r[y])
                    by.update(p)
                    cnt.update(c)
                res.append(({k: v / len(S) / 1e6 for k, v in by.items()}, {k: v / len(S) / 1e6 for k, v in cnt.items()}))
            (bl, cl), (bm, cm) = res
            print('\n%s: %.2f ms in the longest, %.2f in the middle' % (title, sum(cl.values()), sum(cm.values())))
            print('  jobs running at once: ' + ', '.join('%s: %.2f | %.2f' % (n, sum(v for k, v in cl.items() if lo <= k <= hi), sum(v for k, v in cm.items() if lo <= k <= hi))
                                                       for n, lo, hi in (('none', 0, 0), ('one', 1, 1), ('two', 2, 2), ('3-5', 3, 5), ('6+', 6, 99))) + ' ms')
            for k in sorted(set(bl) | set(bm), key=lambda k: -(bl.get(k, 0) - bm.get(k, 0)))[:8 if y - x < 3 else 14]:
                print('    holds up %-36s %6.2f | %6.2f ms  %+.2f' % (label(k) if k else 'nothing runs', bl.get(k, 0), bm.get(k, 0), bl.get(k, 0) - bm.get(k, 0)))

        def within(ev, S):  # indices of events that end in one of the rounds
            iv = sorted((r[0], r[3]) for r in S)
            i = np.searchsorted([v[0] for v in iv], ev['t1'], 'right') - 1
            end = np.array([v[1] for v in iv])
            return ev[(i >= 0) & (ev['t1'] <= end[np.maximum(i, 0)])]

        dur = lambda v: (v['t1'] - v['t0']).astype('f8') / 1e3
        stops = np.sort(np.concatenate([of['SPU_SLEEP'], of['SPU_SPIN']]), order='t0')
        ghz = np.percentile(jobs['bytes'][dur(jobs) > 200] / dur(jobs)[dur(jobs) > 200], 90) if (dur(jobs) > 200).any() else 1
        halves = collections.defaultdict(list)
        for s, t, b in zip(jobs['t0'].tolist(), jobs['t1'].tolist(), jobs['b'].tolist()):
            halves[(b >> 8) & 255].append((s, t))
        starts = {c: np.array([v[0] for v in x]) for c, x in halves.items()}

        def shared(s, t, cpu):
            o = cpu ^ 1
            if o not in halves:
                return 0
            i, r = max(0, np.searchsorted(starts[o], s) - 1), 0
            while i < len(halves[o]) and halves[o][i][0] < t:
                r += max(0, min(t, halves[o][i][1]) - max(s, halves[o][i][0]))
                i += 1
            return r

        print('\nby program, a round in the longest | in the middle: runs, us each, p99 us; processor time / wall; stopped on a line; other half of the core busy too')
        jl, jm = within(jobs, L), within(jobs, M)
        ids = sorted(set(jobs['name'].tolist()), key=lambda i: -dur(jobs[jobs['name'] == i]).sum())[:14]
        for i in ids:
            line = '  %-32s' % label(names[i])
            for S, js_ in ((L, jl), (M, jm)):
                v = js_[js_['name'] == i]
                if not len(v):
                    line += ' | %-52s' % 'none'
                    continue
                d = dur(v)
                stop = 0
                for x in v[d > 20][:400]:
                    z = stops[np.searchsorted(stops['t0'], x['t0']):np.searchsorted(stops['t0'], x['t1'])]
                    stop += dur(z[z['thread'] == x['thread']]).sum()
                some = v[:1500]
                smt = sum(shared(int(x['t0']), int(x['t1']), int(x['b'] >> 8 & 255)) for x in some) / max(1, dur(some).sum() * 1e3)
                line += ' | %6.1f x %6.1f, %6.0f; %3.0f%%; %4.1f%%; %3.0f%%' % (len(v) / len(S), d.mean(), np.percentile(d, 99), 100 * v['bytes'].sum() / ghz / d.sum(), 100 * stop / max(1, d[d > 20][:400].sum()), 100 * smt)
            print(line)

        print('\nworkers, a round in the longest | in the middle')
        for k, text in (('WORKER_SLEEP', 'asleep, nothing to do'), ('WORKER_LOCK', 'waiting for the lock'), ('MODULE', 'inside a workload'), ('JOB', 'running jobs'), ('SPU_SPIN', 'spinning on a line'), ('SPU_SLEEP', 'asleep on a line')):
            v = [within(of[k], S) for S in (L, M)]
            print('  %-28s ' % text + ' | '.join('%7.1f x, %7.2f ms' % (len(x) / len(S), dur(x).sum() / 1e3 / len(S)) for x, S in zip(v, (L, M))))
        kick, sleep = of['KICK'], of['WORKER_SLEEP']
        lat = []
        for g in range(4):
            k, s = kick['t0'][kick['a'] == g], sleep[sleep['b'] == g]
            if len(k) and len(s):
                i = np.searchsorted(k, s['t0'], 'right')  # the first bell after it fell asleep
                ok = i < len(k)
                lat.append((s['t1'][ok].astype('i8') - k[i[ok]].astype('i8')) / 1e3)
        if lat:
            x = np.concatenate(lat)
            x = x[x >= 0]
            print('  from the first bell to a sleeping worker running: p50 %.1f, p90 %.1f, p99 %.1f us (%d); of those woken, back asleep without a job: %.0f %%' % (
                *np.percentile(x, (50, 90, 99)), len(x), 100 * (1 - min(1, len(of['MODULE']) / max(1, len(sleep))))))

        print('\nthe last job of a round')
        ends = np.array(sorted(j[1] for j in J))
        by_end = {j[1]: j for j in J if not j[2].startswith('wws27') and PROGRAMS.get(j[2]) != 'sound'}
        ek = np.array(sorted(by_end))
        for title, S in (('longest', L), ('middle', M)):
            c, gap, prev = collections.Counter(), [], collections.Counter()
            for r in S:
                i = np.searchsorted(ek, r[3], 'right') - 1
                if i < 1:
                    continue
                j = by_end[int(ek[i])]
                c[label(j[2])] += 1
                gap.append((r[3] - j[1]) / 1e3)
                i = np.searchsorted(ek, j[0], 'right') - 1
                if i >= 0:
                    prev[label(by_end[int(ek[i])][2])] += 1
            print('  %-8s %s; seen by the main thread p50 %.0f, p99 %.0f us later; before it started ended: %s' % (
                title, ', '.join('%s %.0f %%' % (k, 100 * v / len(S)) for k, v in c.most_common(4)), *np.percentile(gap, (50, 99)), ', '.join('%s %.0f %%' % (k, 100 * v / len(S)) for k, v in prev.most_common(3))))
        rd = within(of['READY'], M)
        print('\nready counts raised in the middle rounds, by whom: ' + ', '.join('%s -> list %d: %.1f' % (label(names[n]), w, v / len(M)) for (n, w), v in collections.Counter(zip(rd['name'].tolist(), rd['a'].tolist())).most_common(12)) + ' a round')

    v = of['VERTICES']
    if len(v):
        n = v['frame'] & 1023
        v = v[(n > 515) & (n < 640)]  # the first frames of a window have nothing to compare with
        frames = len(set(v['frame'].tolist()))
        tot = v['bytes'].sum()
        same = v['bytes'][v['b'] == 1].sum()
        print('\nvertices, %d frames: %.1f MB a frame in %.0f ranges; %.0f %% of the bytes the same as when sent last' % (frames, tot / frames / 1e6, len(v) / frames, 100 * same / tot))
        key = (v['a'].astype('u8') << 32) | v['bytes']
        first = np.zeros(len(v), bool)
        o = np.lexsort((np.arange(len(v)), key, v['frame']))
        first[o] = np.r_[True, (key[o][1:] != key[o][:-1]) | (v['frame'][o][1:] != v['frame'][o][:-1])]
        print('  sent more than once in one frame: %.1f MB a frame (%.0f %%)' % (v['bytes'][~first].sum() / frames / 1e6, 100 * v['bytes'][~first].sum() / tot))
        ch = v[first & (v['b'] == 0)]
        print('  really new: %.1f MB a frame' % (ch['bytes'].sum() / frames / 1e6))
        print('  by 1 MB of address: MB a frame, share unchanged')
        mb = v['a'] >> 20
        for k in sorted(set(mb.tolist()), key=lambda k: -int(v['bytes'][mb == k].sum()))[:14]:
            x = v[mb == k]
            print('    %03Xxxxxx  %6.2f  %3.0f %%' % (k, x['bytes'].sum() / frames / 1e6, 100 * x['bytes'][x['b'] == 1].sum() / x['bytes'].sum()))
    x = e[e['kind'] == 64 + 14]
    if len(x):
        g = lambda i: e[e['kind'] == 64 + i]
        fr = len(f) - 1
        print('\npixel counts: %.0f a frame read back; conditional drawing: the card stops for one %.2f, the queue %.2f times a frame' % (x['a'].sum() / fr, g(28)['a'].sum() / fr, g(29)['a'].sum() / fr))


if __name__ == '__main__':
    sys.exit(main())
