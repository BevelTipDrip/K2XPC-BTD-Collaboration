"""K2XPC's own per-600-frame GPU lines in a game log, as rates per frame for each period. Standard library only.

    py -3.14 kb/tools/k2xlog.py <k2xpc.log | last_run.log> [--min-draws N] [--csv out.csv]

Every 600 flips the runtime writes (runtime/src/gpu/state.cpp, no switch needed):
  gpu: flip N, X us per draw, GPU Y ms per frame, buffer B, D draws, C clears, P passes, Ba batches; waits W (WU us),
       surface loads SL, copies to guest CG, takeovers T, texture checks TC, uploads U (UK KB), write faults WF,
       pipelines PL (PS stalls, PSU us)
  gpu: us per frame in draw(): indices a, programs b, targets c, textures d, vertices e, state and pass f
The counters after ';' are totals since the start; the draws, clears, passes and batches are those of the last frame
only, and "GPU Y ms per frame" and "us per draw" are the period's averages. This prints, per period of 600 frames:
the GPU's time per frame, the waits for the GPU and their time per frame, texture uploads (count and MB) per frame,
copies to the guest (GPU to CPU readbacks) and surface loads per frame, write faults, pipeline-creation stalls, and the
queue thread's time in draw() per frame. The log has no clock (unless KZ_LOG_TIME=1), so frame times are not here.
--min-draws keeps only periods whose last frame had that many draws (a level, not a menu). Written 2026-12-22.
"""
import argparse
import csv
import re
import sys

FLIP = re.compile(
    r'gpu: flip (\d+), ([\d.]+) us per draw, GPU ([\d.]+) ms per frame, buffer \w+, (\d+) draws, (\d+) clears, '
    r'(\d+) passes, (\d+) batches; waits (\d+) \((\d+) us\), surface loads (\d+), copies to guest (\d+), takeovers (\d+), '
    r'texture checks (\d+), uploads (\d+) \((\d+) KB\), write faults (\d+), pipelines (\d+) \((\d+) stalls, (\d+) us\)')
DRAW = re.compile(r'gpu: us per frame in draw\(\): indices (\d+), programs (\d+), targets (\d+), textures (\d+), '
                  r'vertices (\d+), state and pass (\d+)')
TOTALS = ('waits', 'wait_us', 'loads', 'to_guest', 'takeovers', 'checks', 'uploads', 'upload_kb', 'write_faults',
          'pipelines', 'stalls', 'stall_us')


def read(path):
    rows, last = [], None
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            m = FLIP.search(line)
            if m:
                v = [float(x) if '.' in x else int(x) for x in m.groups()]
                last = dict(zip(('flip', 'us_per_draw', 'gpu_ms', 'draws', 'clears', 'passes', 'batches') + TOTALS, v))
                rows.append(last)
                continue
            m = DRAW.search(line)
            if m and last is not None and 'draw_us' not in last:
                last['draw_us'] = sum(int(x) for x in m.groups())
    return rows


def periods(rows):
    out = []
    for a, b in zip(rows, rows[1:]):
        n = b['flip'] - a['flip']
        if n <= 0:
            continue
        d = {k: (b[k] - a[k]) / n for k in TOTALS}
        out.append(dict(flips='%d-%d' % (a['flip'], b['flip']), draws=b['draws'], gpu_ms=b['gpu_ms'],
                        us_per_draw=b['us_per_draw'], draw_ms=b.get('draw_us', 0) / 1000.0,
                        waits=d['waits'], wait_ms=d['wait_us'] / 1000.0, uploads=d['uploads'],
                        upload_mb=d['upload_kb'] / 1024.0, to_guest=d['to_guest'], loads=d['loads'],
                        write_faults=d['write_faults'], stalls=d['stalls'], stall_ms=d['stall_us'] / 1000.0))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('log')
    ap.add_argument('--min-draws', type=int, default=0)
    ap.add_argument('--csv')
    a = ap.parse_args()
    ps = [p for p in periods(read(a.log)) if p['draws'] >= a.min_draws]
    cols = ('flips', 'draws', 'gpu_ms', 'draw_ms', 'us_per_draw', 'waits', 'wait_ms', 'uploads', 'upload_mb',
            'to_guest', 'loads', 'write_faults', 'stalls', 'stall_ms')
    print('per frame, for each period of flips; draws = the last frame\'s; gpu_ms and us_per_draw = the period\'s '
          'average; draw_ms = queue-thread time in draw() per frame')
    print(' '.join('%11s' % c for c in cols))
    for p in ps:
        print(' '.join('%11s' % p[c] if isinstance(p[c], str) else '%11d' % p[c] if isinstance(p[c], int)
                       else '%11.2f' % p[c] for c in cols))
    print('%d period(s)' % len(ps))
    if a.csv:
        with open(a.csv, 'w', newline='', encoding='utf-8') as f:
            w = csv.DictWriter(f, fieldnames=cols)
            w.writeheader()
            w.writerows(ps)


if __name__ == '__main__':
    sys.exit(main())
