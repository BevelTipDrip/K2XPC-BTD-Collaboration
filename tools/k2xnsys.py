"""An Nsight Systems capture of K2XPC (GPU metrics, GPU context switches), exported to SQLite: what the GPU did, frame by frame.

    "C:/Program Files/NVIDIA Corporation/Nsight Systems 2026.5.1/target-windows-x64/nsys.exe" export --type sqlite --output <x>.sqlite <x>.nsys-rep
    py -3.14 kb/tools/k2xnsys.py <x>.sqlite [<transfers.csv> of the same run]

From the GPU metrics (sampled every 50 us at --gpu-metrics-frequency=20000; metric set ad10x, RTX 4090) each sample is put
in one state: idle (GR Active <= 1 %), "GR busy, SMs idle" (the graphics engine busy with no shader running: barriers,
waits for idle, command fetch, context save and restore), "compute only" (compute warps, no pixel or vertex warps:
on NVIDIA K2XPC's vkCmdCopyBuffer runs as compute on the graphics engine; the copy engines stay idle), "drawing" (pixel
or vertex warps). Printed: ms per second in each state with the PCIe RX share (the GPU reading system memory) in it,
the idle gaps, the GPU contexts that were switched in (process, slices, the idle time from one context's save to the
next one's restore). With the KZ_TRANSFERS table of the same run (its t_ns is QPC ns, as the export's
systemClockNs), each frame of the table inside the capture gets: GPU busy, drawing, compute only, GR busy without SMs,
PCIe RX in MB (the RX share times 32 GB/s, a PCIe 4.0 x16 link's raw rate per direction: an estimate), and the switches
to other contexts.
Written 2026-12-22 (run gpu-half-busy-20261222-214341). Standard library only.
"""
import bisect
import collections
import csv
import sqlite3
import statistics
import sys

METRICS = {10: 'gr', 14: 'sm', 17: 'vtx', 20: 'pix', 23: 'cmp', 31: 'rx', 32: 'tx', 2: 'copy_engine', 34: 'bar1_writes'}
LINK = 32e9  # bytes a second at 100 % PCIe RX: PCIe 4.0 x16, raw, per direction (an estimate)


def state(s):
    if s.get('gr', 0) <= 1:
        return 'idle'
    if s.get('sm', 0) < 5:
        return 'GR busy, SMs idle'
    if s.get('cmp', 0) >= 10 and s.get('pix', 0) < 5 and s.get('vtx', 0) < 1:
        return 'compute only (copies)'
    if s.get('pix', 0) >= 5 or s.get('vtx', 0) >= 1:
        return 'drawing'
    return 'other busy'


def q(v, p):
    v = sorted(v)
    return v[min(len(v) - 1, int(len(v) * p))] if v else 0


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    c = sqlite3.connect('file:%s?mode=ro' % sys.argv[1], uri=True)
    base = c.execute('select systemClockNs from TARGET_INFO_SESSION_START_TIME').fetchone()[0]
    S = collections.defaultdict(dict)
    for ts, mid, v in c.execute('select timestamp, metricId, value from GPU_METRICS where metricId in (%s)' % ','.join(map(str, METRICS))):
        S[ts][METRICS[mid]] = v
    ts = sorted(S)
    n = len(ts)
    step = (ts[-1] - ts[0]) / (n - 1)
    dur = (ts[-1] - ts[0]) / 1e9
    print('%d samples, %.1f us apart, %.2f s' % (n, step / 1e3, dur))
    st = [state(S[t]) for t in ts]
    count, rx = collections.Counter(st), collections.defaultdict(list)
    for t, k in zip(ts, st):
        rx[k].append(S[t].get('rx', 0))
    print('\nms per second in each state; PCIe RX %% in it (mean, p90); MB per second read over PCIe in it [estimate]:')
    for k, v in count.most_common():
        print('  %-24s %7.1f ms/s  RX mean %5.1f p90 %5.1f  ~%6.0f MB/s' % (
            k, v * step / 1e6 / dur, statistics.fmean(rx[k]), q(rx[k], .9), sum(rx[k]) / 100 * LINK * step / 1e9 / dur / 1e6))
    busy = [k != 'idle' for k in st]
    gaps, r = [], 0
    for b in busy:
        if not b:
            r += 1
        elif r:
            gaps.append(r * step / 1e3)
            r = 0
    print('\nGR idle gaps: %d (%.0f a second); length p50 %.0f us, p90 %.0f, p99 %.0f, longest %.0f; >= 1 ms: %d' % (
        len(gaps), len(gaps) / dur, q(gaps, .5), q(gaps, .9), q(gaps, .99), max(gaps or [0]), sum(g >= 1000 for g in gaps)))
    names = {gp: name for gp, name in c.execute('select globalPid, name from PROCESSES')}
    ev = list(c.execute('select timestamp, tag, contextId, globalPid from GPU_CONTEXT_SWITCH_EVENTS order by timestamp'))
    restores = [(t, ctx, gp) for t, tag, ctx, gp in ev if tag == 8]
    saves = [t for t, tag, ctx, gp in ev if tag == 7]
    slices = collections.defaultdict(list)
    for (t0, a, gp), (t1, _, _) in zip(restores, restores[1:]):
        slices[(a, names.get(gp, gp))].append((t1 - t0) / 1e3)
    print('\nGPU contexts switched in (restores), by context:')
    for (ctx, name), v in sorted(slices.items(), key=lambda kv: -len(kv[1])):
        print('  context %-6d %-16s %5d slices, length p10 %6.0f p50 %6.0f p90 %6.0f us' % (ctx, name, len(v), q(v, .1), q(v, .5), q(v, .9)))
    rs = [t for t, _, _ in restores]
    idle = []
    for t in saves:
        j = bisect.bisect_left(rs, t)
        if j < len(rs):
            idle.append((rs[j] - t) / 1e3)
    print('  from a save ending to the next restore starting: p50 %.1f us, p90 %.1f (%d switches)' % (q(idle, .5), q(idle, .9), len(idle)))
    if len(sys.argv) < 3:
        return
    rows = list(csv.DictReader(open(sys.argv[2], newline='', encoding='utf-8')))
    main_ctx = max(slices, key=lambda k: sum(slices[k]))[0]
    others = [t + base for t, ctx, _ in restores if ctx != main_ctx]
    tq = [t + base for t in ts]
    fr = []
    for k in range(1, len(rows)):
        a, b = int(rows[k - 1]['t_ns']), int(rows[k]['t_ns'])
        if a < tq[0] or b > tq[-1]:
            continue
        i, j = bisect.bisect_left(tq, a), bisect.bisect_left(tq, b)
        f = collections.Counter()
        for x in range(i, j):
            s = st[x]
            if s != 'idle':
                f['GPU busy ms'] += step / 1e6
            if s in ('drawing', 'compute only (copies)', 'GR busy, SMs idle'):
                f[s + ' ms'] += step / 1e6
            f['PCIe RX MB'] += S[ts[x]].get('rx', 0) / 100 * LINK * step / 1e9 / 1e6
        f['switches to other contexts'] = bisect.bisect_left(others, b) - bisect.bisect_left(others, a)
        f['frame ms'] = (b - a) / 1e6
        f['frame'] = int(rows[k]['frame'])
        fr.append(f)
    if not fr:
        print('\nno frame of the table lies inside the capture')
        return
    print('\n%d frames of the table inside the capture (frames %d-%d), per frame:' % (len(fr), fr[0]['frame'], fr[-1]['frame']))
    for k in ('frame ms', 'GPU busy ms', 'drawing ms', 'compute only (copies) ms', 'GR busy, SMs idle ms', 'PCIe RX MB', 'switches to other contexts'):
        v = [f[k] for f in fr]
        print('  %-28s p10 %7.2f  p50 %7.2f  p90 %7.2f  max %7.2f' % (k, q(v, .1), q(v, .5), q(v, .9), max(v)))


if __name__ == '__main__':
    sys.exit(main())
