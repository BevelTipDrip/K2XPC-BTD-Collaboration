"""A KZ_TIMELINE log, frame by frame: what the slow frames did on the CPU side, and their row of the transfer table.

    py -3.14 kb/tools/k2xtimeline.py <log with the timeline> [<transfers.csv>] [--slow PCT]

Upstream's tools/bench/tl.py prints the timeline's averages over all its frames; this one splits it at every 'flip' event
and compares the slowest --slow % of frames (default 5) with the middle ones (40th to 60th percentile of frame time):
SPU job time per frame (all workers, workers 0-5 and 6-11, the busiest worker), the engine's main thread waiting in calls
(by return address), GPU batch time, pixel-count waits, the queue thread waiting for jobs; then the SPU programs and the
main thread's waits that grew most in the slow frames, and the slow frames in order. With a KZ_TRANSFERS table of the
same run, it finds the table's frames that match the timeline's flip intervals and prints the same comparison for the
table's columns (transfers, GPU time, the queue thread's draw() time).
Events (runtime/src/gcm.cpp, timeline): 'wws..' / 'elf..' an SPU program, a = worker (low 16 bits), b = ns; 'main call' /
'main import' a wait of the main thread over 15 us, a = kind << 24 | return address, b = ns; 'gpu batch' a = us; 'report
wait' b = ns; queue waits from 'idle' / 'wait for job' / 'wait label' to 'commands' / 'job done' / 'label held'.
Mind what printing the timeline costs: 300 frames made about a million events, and printing them (68 MB into the log,
on a thread of its own) slowed the next 12 s of play to about 19 ms a frame (run of 2026-12-22 21:43): the recorded
frames are clean, the ones after are not.
Written 2026-12-22. Standard library only.
"""
import argparse
import collections
import csv
import re
import statistics
import sys

EVENT = re.compile(r'timeline\s*([\d.]+) ms\s+\(\+\s*-?[\d.]+\) (.{14}) (\w+) (\w+)')


def frames_of(path):
    ev = []
    with open(path, errors='replace') as f:
        for line in f:
            if line.startswith('timeline '):
                m = EVENT.search(line)
                if m:
                    ev.append((float(m[1]), m[2].strip(), int(m[3], 16), int(m[4], 16)))
    ev.sort()
    flips = [e[0] for e in ev if e[1] == 'flip']
    out, j = [], 0
    for k in range(1, len(flips)):
        a, b = flips[k - 1], flips[k]
        f, workers, progs, mains, wait_from = collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter(), None
        while j < len(ev) and ev[j][0] <= a:
            j += 1
        i = j
        while i < len(ev) and ev[i][0] <= b:
            t, w, x, y = ev[i]
            if w[:3] in ('wws', 'elf') and (x & 0xffff) < 32 and y < 50_000_000:
                workers[x & 0xffff] += y / 1e6
                progs[w] += y / 1e6
                f['spu_ms'] += y / 1e6
            elif w in ('main call', 'main import'):
                f['main_wait_ms'] += y / 1e6
                mains['%s %06X' % (w[5:], x & 0xffffff)] += y / 1e6
            elif w == 'gpu batch' and x < 60000:
                f['gpu_ms'] += x / 1e3
            elif w == 'report wait':
                f['report_wait_ms'] += y / 1e6
            if w in ('idle', 'wait for job', 'wait label'):
                wait_from = (t, w)
            if w in ('commands', 'job done', 'label held') and wait_from:
                f['queue_' + wait_from[1].replace(' ', '_') + '_ms'] += t - wait_from[0]
                wait_from = None
            i += 1
        f['frame_ms'] = b - a
        f['busiest_worker_ms'] = max(workers.values()) if workers else 0
        f['workers_0_5_ms'] = sum(workers[w] for w in range(0, 6))
        f['workers_6_11_ms'] = sum(workers[w] for w in range(6, 12))
        out.append((f, progs, mains))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('log')
    ap.add_argument('transfers', nargs='?')
    ap.add_argument('--slow', type=float, default=5.0)
    a = ap.parse_args()
    frames = frames_of(a.log)
    if len(frames) < 20:
        raise SystemExit('fewer than 20 timeline frames in %s' % a.log)
    ft = sorted(x[0]['frame_ms'] for x in frames)
    p = lambda q: ft[min(len(ft) - 1, int(len(ft) * q / 100.0))]
    print('%d timeline frames: p50 %.2f, p90 %.2f, p99 %.2f, longest %.2f ms' % (len(ft), p(50), p(90), p(99), ft[-1]))
    order = sorted(range(len(frames)), key=lambda i: frames[i][0]['frame_ms'])
    n = len(order)
    slow, mid = order[n - max(1, int(n * a.slow / 100.0)):], order[int(n * 0.4):max(int(n * 0.6), int(n * 0.4) + 1)]
    mean = lambda sel, k: statistics.fmean(frames[i][0][k] for i in sel)
    print('\n%-30s %10s %10s   (slowest %g %%: %d frames; middle 40-60 %%: %d)' % ('per frame', 'slow', 'middle', a.slow, len(slow), len(mid)))
    for k in ('frame_ms', 'spu_ms', 'workers_6_11_ms', 'workers_0_5_ms', 'busiest_worker_ms', 'main_wait_ms', 'gpu_ms',
              'report_wait_ms', 'queue_idle_ms', 'queue_wait_for_job_ms', 'queue_wait_label_ms'):
        print('%-30s %10.3f %10.3f' % (k, mean(slow, k), mean(mid, k)))
    for title, d in (('SPU programs', 1), ("the main thread's waits", 2)):
        s, m = collections.Counter(), collections.Counter()
        for i in slow:
            s.update(frames[i][d])
        for i in mid:
            m.update(frames[i][d])
        print('\n%s, ms per frame (slow / middle), largest growth first:' % title)
        for k in sorted(set(s) | set(m), key=lambda k: -(s[k] / len(slow) - m[k] / len(mid)))[:10]:
            print('  %-22s %8.3f %8.3f' % (k, s[k] / len(slow), m[k] / len(mid)))
    print('\nthe slow frames, in order:')
    for i in sorted(slow):
        f = frames[i][0]
        print('  #%-4d %6.2f ms  SPU %6.2f (6-11 %6.2f, busiest worker %5.2f)  main waits %5.2f  GPU %5.2f' % (
            i, f['frame_ms'], f['spu_ms'], f['workers_6_11_ms'], f['busiest_worker_ms'], f['main_wait_ms'], f['gpu_ms']))
    if a.transfers:
        with open(a.transfers, newline='', encoding='utf-8') as fh:
            rows = list(csv.DictReader(fh))
        tl = [x[0]['frame_ms'] for x in frames]
        table = [float(r['frame_ms']) for r in rows]
        best = min(range(len(table) - len(tl)), key=lambda o: sum(abs(table[o + i] - tl[i]) for i in range(len(tl))))
        err = statistics.fmean(abs(table[best + i] - tl[i]) for i in range(len(tl)))
        print('\ntimeline frame #0 = table frame %s (frame times differ by %.3f ms on average: %s)' % (
            rows[best]['frame'], err, 'matched' if err < 0.05 else 'NOT a match, ignore what follows'))
        for k in [c for c in rows[0] if c not in ('frame', 't_ns')]:
            s = statistics.fmean(float(rows[best + i][k]) for i in slow)
            m = statistics.fmean(float(rows[best + i][k]) for i in mid)
            print('  %-16s slow %14.3f   middle %14.3f' % (k, s, m))


if __name__ == '__main__':
    sys.exit(main())
