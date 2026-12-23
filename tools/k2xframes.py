"""A KZ_TRANSFERS table (one row per frame, kb card frame-transfers): lows, stability, and what the slow frames did.

    py -3.14 kb/tools/k2xframes.py <transfers.csv> [--from N] [--to N] [--slow PCT] [--windows S] [--spikes N]

Leads with the lows and the stability of the frame times, never with averages (the user, 2026-12-22: "the average,
especially in these early stages, is deceptive. We want to look at .1% lows, and general frame stability"):
- frame time percentiles (50, 90, 99, 99.9, longest) and the 1 % / 0.1 % lows as fps, both ways they are counted:
  the 99th / 99.9th percentile frame, and the mean of the slowest 1 % / 0.1 % of frames;
- stability: the spread of frame times, the change from one frame to the next, frames 1.5x / 2x over the median of
  the 61 frames around them (spikes) per minute, and the longest runs of frames 1.25x over that median;
- --windows S: the same lows per window of S seconds, to find where in the run they are;
- the slowest --slow % of frames (default 1) beside the middle ones (40th to 60th percentile of frame time): every
  column's mean, for the frame itself and the frame after it (gpu_ms and the batch counters trail their frame by a
  batch or two), with ratios;
- --spikes N: the N longest frames with their own row and the next.
Means appear only inside that comparison, of rows already chosen by frame time.
--from / --to: frame numbers (the table's first column); use them to keep only the level, without menus and loading.
Columns (runtime/src/gpu/state.cpp, xfer_write): gpu_ms is the GPU time of the batches that finished since the last flip;
draw_ms the queue thread's time in draw(); waits / wait_ms the queue waiting for the GPU; report_waits / report_wait_ms the
engine's main thread waiting for a pixel count; ring_bytes everything written to the host ring (index, constants, staging
for textures, surfaces and mirror pages: the GPU reads index and constants from host memory over PCIe); vertex_bytes
vertex data staged per draw and copied to VRAM; mirror_bytes pages of the RSX local memory mirror uploaded again;
pre_waits batches whose copies had to wait for earlier vertex work (a barrier).
Written 2026-12-22; stability measures added the same day. Standard library only.
"""
import argparse
import csv
import statistics
import sys


def pct(sorted_v, p):
    return sorted_v[min(len(sorted_v) - 1, int(len(sorted_v) * p / 100.0))]


def worst_mean(sorted_v, p):
    k = max(1, int(round(len(sorted_v) * p / 100.0)))
    return statistics.fmean(sorted_v[-k:])


def rolling_median(v, half=30):
    out = []
    for i in range(len(v)):
        w = sorted(v[max(0, i - half):i + half + 1])
        out.append(w[len(w) // 2])
    return out


def lows_line(ft):
    s = sorted(ft)
    return ('median %6.2f ms | 1%% low %6.1f fps (p99 %6.2f ms), mean of slowest 1%% %6.1f fps | '
            '0.1%% low %6.1f fps (p99.9 %6.2f ms), mean of slowest 0.1%% %6.1f fps | longest %6.2f ms' % (
                statistics.median(s), 1000 / pct(s, 99), pct(s, 99), 1000 / worst_mean(s, 1),
                1000 / pct(s, 99.9), pct(s, 99.9), 1000 / worst_mean(s, 0.1), s[-1]))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('csv')
    ap.add_argument('--from', dest='lo', type=int, default=0)
    ap.add_argument('--to', dest='hi', type=int, default=1 << 62)
    ap.add_argument('--slow', type=float, default=1.0)
    ap.add_argument('--windows', type=float, default=0)
    ap.add_argument('--spikes', type=int, default=0)
    a = ap.parse_args()
    with open(a.csv, newline='', encoding='utf-8') as f:
        rows = [{k: float(v) for k, v in r.items()} for r in csv.DictReader(f)]
    rows = [r for r in rows if a.lo <= r['frame'] <= a.hi and r['frame_ms'] > 0]
    if len(rows) < 100:
        raise SystemExit('fewer than 100 frames in that range')
    ft = [r['frame_ms'] for r in rows]
    s = sorted(ft)
    secs = sum(ft) / 1000.0
    print('%d frames, %.1f s; frame %.0f to %.0f' % (len(rows), secs, rows[0]['frame'], rows[-1]['frame']))
    print('frame time: p50 %.2f, p90 %.2f, p99 %.2f, p99.9 %.2f, longest %.2f ms' % (
        pct(s, 50), pct(s, 90), pct(s, 99), pct(s, 99.9), s[-1]))
    print('lows: ' + lows_line(ft))

    # Stability.
    d = [abs(ft[i] - ft[i - 1]) for i in range(1, len(ft))]
    ds = sorted(d)
    med = rolling_median(ft)
    over = lambda k: sum(1 for x, m in zip(ft, med) if x > k * m)
    runs, run = [], 0
    for x, m in zip(ft, med):
        if x > 1.25 * m:
            run += 1
        elif run:
            runs.append(run)
            run = 0
    if run:
        runs.append(run)
    runs.sort(reverse=True)
    mins = secs / 60.0
    print('stability: spread (stddev) %.2f ms; frame-to-frame change median %.2f, p90 %.2f, p99 %.2f, largest %.2f ms' % (
        statistics.pstdev(ft), pct(ds, 50), pct(ds, 90), pct(ds, 99), ds[-1]))
    print('spikes over the median of the 61 frames around them: 1.5x %d (%.0f a minute), 2x %d (%.0f a minute); '
          'longest runs of frames 1.25x over it: %s' % (over(1.5), over(1.5) / mins, over(2), over(2) / mins,
                                                       ', '.join(str(x) for x in runs[:8]) or 'none'))

    if a.windows:
        print('\nper %g s window (frame numbers, then the lows of that window):' % a.windows)
        start, acc = 0, 0.0
        for i, x in enumerate(ft):
            acc += x
            if acc >= a.windows * 1000 or i == len(ft) - 1:
                w = ft[start:i + 1]
                if len(w) >= 20:
                    ws = sorted(w)
                    print('  %6.0f-%6.0f  p50 %6.2f  p99 %6.2f  longest %7.2f ms  1%% low %6.1f fps  spikes 2x %3d' % (
                        rows[start]['frame'], rows[i]['frame'], pct(ws, 50), pct(ws, 99), ws[-1], 1000 / pct(ws, 99),
                        sum(1 for k in range(start, i + 1) if ft[k] > 2 * med[k])))
                start, acc = i + 1, 0.0

    traffic = lambda k: sum(r[k] for r in rows) / secs / 1e6
    print('\nper second (totals over the range, not per frame): ring %.1f MB (index %.1f, VS constants %.1f, FS constants %.1f, '
          'textures %.1f, surfaces %.1f, mirror pages %.1f), vertex staging %.1f MB, read back %.1f MB' % (
              traffic('ring_bytes'), traffic('index_bytes'), traffic('vs_const_bytes'), traffic('fs_const_bytes'),
              traffic('texture_bytes'), traffic('surface_bytes'), traffic('mirror_bytes'), traffic('vertex_bytes'),
              traffic('flush_bytes')))

    # The slow frames against the middle ones, the frame itself and the one after.
    idx = sorted(range(len(rows) - 1), key=lambda i: ft[i])
    n = len(idx)
    slow = idx[n - max(1, int(n * a.slow / 100.0)):]
    mid = idx[int(n * 0.4):max(int(n * 0.6), int(n * 0.4) + 1)]
    cols = [k for k in rows[0] if k not in ('frame', 't_ns')]
    mean = lambda sel, k, off: statistics.fmean(rows[i + off][k] for i in sel)
    ratio = lambda x, y: '%.2f' % (x / y) if y else ('-' if not x else 'new')
    print('\n%-16s %12s %12s %7s | %12s %12s %7s   (slowest %g %%: %d frames; middle 40-60 %%: %d frames)' % (
        'column', 'slow frame', 'middle', 'ratio', 'frame after', 'middle', 'ratio', a.slow, len(slow), len(mid)))
    for k in cols:
        s0, m0, s1, m1 = mean(slow, k, 0), mean(mid, k, 0), mean(slow, k, 1), mean(mid, k, 1)
        print('%-16s %12.3f %12.3f %7s | %12.3f %12.3f %7s' % (k, s0, m0, ratio(s0, m0), s1, m1, ratio(s1, m1)))

    if a.spikes:
        keys = ['frame', 'frame_ms', 'gpu_ms', 'draw_ms', 'draws', 'batches', 'waits', 'wait_ms', 'report_waits',
                'report_wait_ms', 'vertex_bytes', 'mirror_bytes', 'texture_uploads', 'texture_bytes', 'surface_loads',
                'flushes', 'write_faults', 'read_faults', 'pipeline_stalls', 'stall_ms', 'pre_waits']
        print('\nthe %d longest frames (each with the frame after it):' % a.spikes)
        print('  ' + ' '.join('%10s' % k[:10] for k in keys))
        for i in sorted(range(len(rows) - 1), key=lambda i: -ft[i])[:a.spikes]:
            for j in (i, i + 1):
                print(('  ' if j == i else '+ ') + ' '.join('%10.3f' % rows[j][k] if isinstance(rows[j][k], float) and rows[j][k] % 1
                                                         else '%10d' % rows[j][k] for k in keys))


if __name__ == '__main__':
    sys.exit(main())
