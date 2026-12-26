"""A KZ_WAITS file: who waited for whom, and what was sent each way, in the long frames against the typical ones.

    py -3.14 kb/tools/k2xwaits.py <file.waits> [--from N] [--to N] [--slow PCT] [--frame N]

The file (runtime/src/audit.h, gpu/audit.cpp; kb card wait-audit) holds every wait and transfer as an event with a
beginning and an end, on one clock: the card's times are converted to the CPU's. A frame here is the time between two
flips on the queue thread; an event that crosses a flip counts in each frame for the part that lies in it. Printed, never
from averages of the whole run (the user, 2026-12-22), always the slowest --slow % of frames (default 2) beside the
middle ones (40th to 60th percentile):
- lows and frame-to-frame change of the range;
- waits: ms per frame covered by each kind (overlapping events of a kind counted once), with 'grows': the ms it grows
  for each ms a frame is longer, over all frames (1.0: this wait is the whole difference; 0: not involved);
- the card: ms working, ms idle, and what the CPU side was doing while the card was idle;
- who waited for the card, by the function that asked; labels by address (held how long, who polled them); the main
  thread's waits by return address;
- transfers up, down and inside the card, by kind: times and KB per frame; with KZ_WAITS_HASH=1 the unchanged share.
--from / --to: flip numbers (keep only the level). --frame N: the events of one frame, in order.
Written 2026-12-22. Standard library only.
"""
import argparse
import bisect
import collections
import statistics
import struct
import sys

KINDS = ['', 'FLIP', 'CLOSE', 'RECORD', 'SUBMIT', 'ACQUIRE', 'PRESENT', 'GPU_COPIES', 'GPU_DRAWS', 'RETIRE', 'LABEL_HELD',
         'LABEL_NOW', 'LABEL_EARLY', 'REPORT', 'REPORT_WAIT', 'QUEUE_IDLE', 'QUEUE_JOB', 'QUEUE_LABEL', 'QUEUE_ASIDE',
         'GPU_WAIT', 'PAGE_WAIT', 'DOWNLOAD', 'MAIN_WAIT', 'SPU_SLEEP', 'LABEL_POLL', 'JOB', 'MODULE', 'READY', 'KICK',
         'WORKER_SLEEP', 'WORKER_LOCK', 'SPU_SPIN', 'VERTICES', 'RAYS', 'RAY_PIECE', 'TOUCH', 'TOUCH_RUN', 'QUEUE_STAGE', 'TICK',
         'SLOW_DRAW', 'CARD_MEMORY', 'MAIN_AT', 'MARK']  # from JOB on: k2xjobs.py
K = {n: i for i, n in enumerate(KINDS) if n}
COUNTERS = ['UP_TEXTURE', 'UP_SURFACE', 'UP_MIRROR', 'UP_VERTEX_MAIN', 'UP_VERTEX_HOT', 'UP_VERTEX_BUSY', 'UP_VERTEX_OTHER',
            'UP_INDEX', 'UP_VS_CONST', 'UP_FS_CONST', 'UP_POST', 'UP_PARAMS', 'SAME_VERTEX', 'SAME_INDEX', 'DOWN_COUNTS',
            'DOWN_TIMES', 'DOWN_OTHER', 'GPU_COPY', 'GPU_BLIT', 'BAR_COLOR_READ', 'BAR_DEPTH_READ', 'BAR_TRANSFER', 'BAR_COMPUTE',
            'BAR_OTHER', 'UPLOAD_WAITS', 'PRE_WAITS', 'SETTLE_NS', 'SPU_RUN_NS', 'COND_DRAIN', 'COND_WAIT', 'OLD_READ', 'OLD_WRONG', 'RAY_CASTS',
            'RAYS_HELPED', 'CHORE_NS', 'VERTEX_KEPT', 'VERTEX_AGAIN', 'TEXTURE_CHECK', 'LIGHTS_EARLY', 'RAYS_KNOWN', 'RAYS_FREE', 'RAYS_AGAIN', 'PARTICLES_LATE', 'PARTICLES_FORCED', 'PARTICLES_KEPT', 'LIST_HALVES']  # RAYS_HELPED: in files of 2026-12-23 before 01:30 the place of RAYS_NONE (KZ_PARTICLE_RAYS=0, removed)
WAITS = [('QUEUE_JOB', "queue waits for a job's commands"), ('QUEUE_ASIDE', 'queue waits for the post effects'),
         ('QUEUE_LABEL', 'queue waits for a label'), ('QUEUE_IDLE', 'queue has no commands'),
         ('GPU_WAIT', 'K2XPC waits for the card'), ('REPORT_WAIT', 'main thread waits for a pixel count'),
         ('MAIN_WAIT', 'main thread waits in calls'), ('PAGE_WAIT', 'game thread waits for a page on the card'),
         ('LABEL_HELD', 'a label is held back'), ('REPORT', 'a pixel count is on its way back'),
         ('LABEL_POLL', 'an SPU program polls a label'), ('SPU_SLEEP', 'an SPU program sleeps on a line'),
         ('RECORD', 'recorder writes commands'), ('SUBMIT', 'vkQueueSubmit'), ('ACQUIRE', 'waits for a swapchain image'),
         ('PRESENT', 'vkQueuePresent')]
Ev = struct.Struct('<QQQIIIIII')


def load(path):
    d = open(path, 'rb').read()
    if d[:8] != b'KZWAITS1':
        raise SystemExit('not a KZ_WAITS file: %s' % path)
    size, names_n = struct.unpack_from('<II', d, 8)
    n, = struct.unpack_from('<Q', d, 16)
    at, names = 24, []
    for _ in range(names_n):
        k, = struct.unpack_from('<I', d, at)
        names.append(d[at + 4:at + 4 + k].decode('utf-8', 'replace'))
        at += 4 + k
    if size != Ev.size:
        raise SystemExit('events of %d bytes: this reader knows %d' % (size, Ev.size))
    n = min(n, (len(d) - at) // size)
    return names, [e for e in Ev.iter_unpack(memoryview(d)[at:at + n * size]) if e[3]]


def union(spans):
    out = []
    for a, b in sorted(spans):
        if b <= a:
            continue
        if out and a <= out[-1][1]:
            out[-1][1] = max(out[-1][1], b)
        else:
            out.append([a, b])
    return out


def per_frame(spans, flips):  # ns of each frame covered by sorted, disjoint spans
    r = [0] * (len(flips) - 1)
    for a, b in spans:
        i = max(0, bisect.bisect_right(flips, a) - 1)
        while i < len(r) and flips[i] < b:
            r[i] += max(0, min(b, flips[i + 1]) - max(a, flips[i]))
            i += 1
    return r


def minus(a, b):  # the parts of a that no span of b covers; both sorted and disjoint
    out, j = [], 0
    for s, e in a:
        while j < len(b) and b[j][1] <= s:
            j += 1
        k = j
        while k < len(b) and b[k][0] < e:
            if b[k][0] > s:
                out.append([s, b[k][0]])
            s = max(s, b[k][1])
            k += 1
        if s < e:
            out.append([s, e])
    return out


def both(a, b):
    return minus(a, minus(a, b))


def pct(v, p):
    v = sorted(v)
    return v[min(len(v) - 1, int(len(v) * p / 100.0))] if v else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('file')
    ap.add_argument('--from', dest='lo', type=int, default=0)
    ap.add_argument('--to', dest='hi', type=int, default=1 << 62)
    ap.add_argument('--slow', type=float, default=2.0)
    ap.add_argument('--frame', type=int)
    a = ap.parse_args()
    names, ev = load(a.file)
    fl = sorted((e[0], e[4]) for e in ev if e[3] == K['FLIP'])
    if a.frame is not None:
        a.lo, a.hi = a.frame - 1, a.frame
    fl = [f for f in fl if a.lo <= f[1] <= a.hi]
    if len(fl) < 2:
        raise SystemExit('%d events, %d flips in that range' % (len(ev), len(fl)))
    flips = [f[0] for f in fl]
    t0, t1 = flips[0], flips[-1]
    ev = [e for e in ev if e[1] >= t0 and e[0] <= t1]
    if a.frame is not None:
        print('frame %d: %.2f ms' % (a.frame, (t1 - t0) / 1e6))
        for e in sorted(ev):
            what = KINDS[e[3]] if e[3] < len(KINDS) else 'COUNT ' + COUNTERS[e[3] - 64]
            print('%8.3f ms  +%7.3f  thread %-6d %-20s a %08X b %08X %9d bytes  %s' % (
                (e[0] - t0) / 1e6, (e[1] - e[0]) / 1e6, e[7], what, e[4], e[5], e[2], names[e[6]] if e[6] < len(names) else ''))
        return
    ft = [(q - p) / 1e6 for p, q in zip(flips, flips[1:])]
    n = len(ft)
    order = sorted(range(n), key=lambda i: ft[i])
    slow = order[n - max(1, int(n * a.slow / 100.0)):]
    mid = order[int(n * .4):max(int(n * .6), int(n * .4) + 1)]
    change = [abs(y - x) for x, y in zip(ft, ft[1:])] or [0]
    print('%d frames (flips %d to %d), %d events' % (n, fl[0][1], fl[-1][1], len(ev)))
    print('p50 %.2f, p99 %.2f (%.1f fps), p99.9 %.2f (%.1f fps), longest %.2f ms; frame-to-frame change p50 %.2f, p99 %.2f ms' % (
        pct(ft, 50), pct(ft, 99), 1000 / pct(ft, 99), pct(ft, 99.9), 1000 / pct(ft, 99.9), max(ft), pct(change, 50), pct(change, 99)))
    mean = lambda sel, v: statistics.fmean(v[i] for i in sel)
    sd2 = statistics.pvariance(ft)

    def grows(v):
        if not sd2:
            return 0
        mv, mf = statistics.fmean(v), statistics.fmean(ft)
        return sum((x - mv) * (y - mf) for x, y in zip(v, ft)) / n / sd2

    def row(label, v, unit='%9.3f'):
        print(('  %-46s ' + unit + ' ' + unit + '  %+6.2f') % (label, mean(slow, v), mean(mid, v), grows(v)))

    kinds = collections.defaultdict(list)
    for e in ev:
        kinds[e[3]].append(e)
    span = {k: union((e[0], e[1]) for e in kinds[K[k]]) for k, _ in WAITS}
    print('\nwaits, ms per frame%s   slowest    middle   grows   (slowest %g %%: %d frames; middle: %d)' % (' ' * 22, a.slow, len(slow), len(mid)))
    print('  %-46s %9.3f %9.3f' % ('the frame', mean(slow, ft), mean(mid, ft)))
    for k, label in WAITS:
        if span[k]:
            row(label, [x / 1e6 for x in per_frame(span[k], flips)])

    work = union([(e[0], e[1]) for e in kinds[K['GPU_COPIES']] + kinds[K['GPU_DRAWS']]])
    if work:
        idle = minus([[t0, t1]], work)
        print('\nthe card, ms per frame')
        row('working', [x / 1e6 for x in per_frame(work, flips)])
        row('  of it from a batch\'s start to its copies\' end', [x / 1e6 for x in per_frame(union((e[0], e[1]) for e in kinds[K['GPU_COPIES']]), flips)])
        row('idle', [x / 1e6 for x in per_frame(idle, flips)])
        left = idle
        for k, label in (('SUBMIT', 'idle, a submit under way'), ('RECORD', 'idle, the recorder still writing'), ('QUEUE_JOB', "idle, queue waits for a job's commands"),
                         ('QUEUE_ASIDE', 'idle, queue waits for the post effects'), ('QUEUE_LABEL', 'idle, queue waits for a label'), ('QUEUE_IDLE', 'idle, queue has no commands'),
                         ('GPU_WAIT', 'idle, K2XPC waits for the card')):
            if span[k]:
                row('  ' + label, [x / 1e6 for x in per_frame(both(left, span[k]), flips)])
                left = minus(left, span[k])
        row('  idle, none of these: the queue is translating', [x / 1e6 for x in per_frame(left, flips)])
        gaps = [(b - s) / 1e3 for s, b in idle]
        print('  idle gaps: %.1f a frame, p50 %.0f us, p99 %.0f us, longest %.0f us' % (len(gaps) / n, pct(gaps, 50), pct(gaps, 99), max(gaps or [0])))
        done = {e[4]: e[1] for e in kinds[K['GPU_DRAWS']]}
        begun = {e[4]: e[0] for e in kinds[K['GPU_COPIES']]}
        late = [(e[1] - done[e[4]]) / 1e3 for e in kinds[K['RETIRE']] if e[4] in done]
        wait = [(begun[e[4]] - e[0]) / 1e3 for e in kinds[K['RETIRE']] if e[4] in begun]
        if late:
            print('  a batch: %.1f a frame; from submit to the card starting it p50 %.0f, p99 %.0f us; from its end to the queue noticing p50 %.0f, p99 %.0f us' % (
                len(late) / n, pct(wait, 50), pct(wait, 99), pct(late, 50), pct(late, 99)))

    frame_of = lambda t: min(n - 1, max(0, bisect.bisect_right(flips, t) - 1))

    def table(title, evs, key, top=10):
        by = collections.defaultdict(lambda: [0, 0, [0.0] * n])
        for e in evs:
            x = by[key(e)]
            x[0] += 1
            x[1] = max(x[1], e[1] - e[0])
            x[2][frame_of(e[1])] += (e[1] - e[0]) / 1e6
        if not by:
            return
        print('\n%s: times a frame | ms a frame in the slowest, the middle | grows | longest' % title)
        for k, x in sorted(by.items(), key=lambda q: -sum(q[1][2]))[:top]:
            print('  %-52s %7.2f | %8.3f %8.3f | %+5.2f | %.2f ms' % (k, x[0] / n, mean(slow, x[2]), mean(mid, x[2]), grows(x[2]), x[1] / 1e6))

    nm = lambda e: names[e[6]] if e[6] < len(names) else '?'
    table('who waited for the card', kinds[K['GPU_WAIT']], nm)
    closes = collections.Counter(nm(e) for e in kinds[K['CLOSE']])
    print('\nwhy batches were closed: ' + ', '.join('%s %.2f' % (k, v / n) for k, v in closes.most_common(8)) + ' a frame')
    table('labels held back, by address', kinds[K['LABEL_HELD']], lambda e: '%08X' % e[4])
    print('labels stored at once: %.2f a frame; stored early: %s' % (len(kinds[K['LABEL_NOW']]) / n, ', '.join(
        '%08X %.2f' % (k, v / n) for k, v in collections.Counter(e[4] for e in kinds[K['LABEL_EARLY']]).most_common(4)) or 'none'))
    table('labels polled by SPU programs', kinds[K['LABEL_POLL']], lambda e: '%08X, looked %s' % (e[4], 'once' if e[5] < 2 else 'again and again'))
    table("the main thread's waits, by return address", kinds[K['MAIN_WAIT']], lambda e: '%08X %s' % (e[4], 'import' if not e[5] else 'system call %d' % e[5]))
    table('game threads waiting for a page on the card', kinds[K['PAGE_WAIT']], lambda e: '%08X %s, thread %d' % (e[4] & ~4095, 'write' if e[5] else 'read', e[7]))
    table('surfaces copied to the game\'s memory', kinds[K['DOWNLOAD']], lambda e: '%08X %dx%d: %s' % (e[4], e[5] >> 16, e[5] & 65535, nm(e)))

    print('\ntransfers and barriers, a frame: times and KB in the slowest | in the middle')
    for c, label in enumerate(COUNTERS):
        es = kinds.get(64 + c)
        if not es:
            continue
        times, size = [0.0] * n, [0.0] * n
        for e in es:
            i = bisect.bisect_left(flips, e[0]) - 1
            if 0 <= i < n:
                times[i] += e[4]
                size[i] += e[2]
        if label.endswith('_NS'):
            print('  %-16s %9.0f x %8.3f ms | %9.0f x %8.3f ms' % (label[:-3], mean(slow, times), mean(slow, size) / 1e6, mean(mid, times), mean(mid, size) / 1e6))
        elif label == 'GPU_BLIT':  # counted in pixels
            print('  %-16s %9.1f x %9.2f Mpx | %9.1f x %9.2f Mpx' % (label, mean(slow, times), mean(slow, size) / 1e6, mean(mid, times), mean(mid, size) / 1e6))
        else:
            print('  %-16s %9.1f x %9.1f KB | %9.1f x %9.1f KB' % (label, mean(slow, times), mean(slow, size) / 1024, mean(mid, times), mean(mid, size) / 1024))


if __name__ == '__main__':
    sys.exit(main())
