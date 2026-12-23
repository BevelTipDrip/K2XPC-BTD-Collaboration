"""A KZ_TRANSFERS table (one row per frame, kb card frame-transfers): frame times, and what the slow frames did differently.

    py -3.14 kb/tools/k2xframes.py <transfers.csv> [--from N] [--to N] [--slow PCT]

Prints the frame times (average, median, 1 % and 0.1 % low as fps, longest frame), the traffic per second (written for
the GPU through host memory, read back), and a table of every column's mean in the slowest frames (top --slow %, default
1) beside the middle ones (40th to 60th percentile of frame time), with their ratio. --from / --to: frame numbers.
Columns (runtime/src/gpu/state.cpp, xfer_write): gpu_ms is the GPU time of the batches that finished since the last flip
(it trails its frame by a batch or two); draw_ms the queue thread's time in draw(); waits / wait_ms the queue waiting for
the GPU; report_waits / report_wait_ms the engine's main thread waiting for a pixel count; ring_bytes everything written
to the host ring (index, constants, staging for textures, surfaces and mirror pages: the GPU reads index and constants
from host memory over PCIe); vertex_bytes vertex data staged per draw and copied to VRAM; mirror_bytes pages of the RSX
local memory mirror uploaded again; pre_waits batches whose copies had to wait for earlier vertex work (a barrier).
Written 2026-12-22. Standard library only.
"""
import argparse
import csv
import statistics
import sys


def pct(sorted_v, p):
    return sorted_v[min(len(sorted_v) - 1, int(len(sorted_v) * p / 100.0))]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('csv')
    ap.add_argument('--from', dest='lo', type=int, default=0)
    ap.add_argument('--to', dest='hi', type=int, default=1 << 62)
    ap.add_argument('--slow', type=float, default=1.0)
    a = ap.parse_args()
    with open(a.csv, newline='', encoding='utf-8') as f:
        rows = [{k: float(v) for k, v in r.items()} for r in csv.DictReader(f)]
    rows = [r for r in rows if a.lo <= r['frame'] <= a.hi and r['frame_ms'] > 0]
    if not rows:
        raise SystemExit('no frames in that range')
    ft = sorted(r['frame_ms'] for r in rows)
    secs = sum(ft) / 1000.0
    print('%d frames, %.1f s; frame %.0f to %.0f' % (len(rows), secs, rows[0]['frame'], rows[-1]['frame']))
    print('fps: average %.1f, median %.1f, 1%% low %.1f, 0.1%% low %.1f; longest frame %.2f ms' % (
        len(rows) / secs, 1000 / statistics.median(ft), 1000 / pct(ft, 99), 1000 / pct(ft, 99.9), ft[-1]))
    tot = lambda k: sum(r[k] for r in rows)
    print('GPU busy %.0f %% of the time (gpu_ms / frame_ms); queue thread in draw() %.0f %%' % (
        100 * tot('gpu_ms') / tot('frame_ms'), 100 * tot('draw_ms') / tot('frame_ms')))
    mb = lambda k: tot(k) / secs / 1e6
    print('per second: ring %.1f MB (index %.1f, VS constants %.1f, FS constants %.1f, textures %.1f, surfaces %.1f, mirror pages %.1f), '
          'vertex staging %.1f MB, read back %.1f MB' % (mb('ring_bytes'), mb('index_bytes'), mb('vs_const_bytes'), mb('fs_const_bytes'),
                                                        mb('texture_bytes'), mb('surface_bytes'), mb('mirror_bytes'), mb('vertex_bytes'),
                                                        mb('flush_bytes')))
    order = sorted(rows, key=lambda r: r['frame_ms'])
    n = len(order)
    slow = order[n - max(1, int(n * a.slow / 100.0)):]
    mid = order[int(n * 0.4):max(int(n * 0.6), int(n * 0.4) + 1)]
    cols = [k for k in rows[0] if k not in ('frame', 't_ns')]
    print('\n%-16s %14s %14s %8s   (slowest %g %%: %d frames; middle: %d frames)' % ('column', 'slowest', 'middle', 'ratio', a.slow, len(slow), len(mid)))
    for k in cols:
        s, m = statistics.fmean(r[k] for r in slow), statistics.fmean(r[k] for r in mid)
        print('%-16s %14.3f %14.3f %8s' % (k, s, m, '%.2f' % (s / m) if m else ('-' if not s else 'new')))


if __name__ == '__main__':
    sys.exit(main())
