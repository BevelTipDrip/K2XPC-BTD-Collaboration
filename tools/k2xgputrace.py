"""An exported GPU Trace of Nsight Graphics, by pass: where the card's front end waits for a drain, how many there are, and how full the shader units are.

    py -3.14 kb/tools/k2xgputrace.py FOLDER [rows]     FOLDER holds GPUTRACE_FRAME.xls and GPUTRACE_REGIMES.xls (k2xauto.py with K2X_NGFX and KZ_LABELS=1)
Middle of the traced frames. Written 2026-12-30 (gpu-underused)."""
import collections, os, re, sys
import numpy as np

D, N = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 45
read = lambda f: [l.rstrip('\r\n').split('\t') for l in open(os.path.join(D, f), encoding='utf-8', errors='replace')]
num = lambda x: float(x) if re.fullmatch(r'[-+0-9.eE]+', x or '') else np.nan
F = {r[0]: np.array([num(x) for x in r[1:]]) for r in read('GPUTRACE_FRAME.xls') if len(r) > 1}
ms = {r[0]: np.array([num(x) for x in r[1:]]) for r in read('FRAME.xls') if len(r) > 1}
def f(key):
    k = [x for x in F if key in x]
    return np.nanmedian(F[k[0]]) if k else np.nan
A, WFI, IDLE = 'gr__cycles_active.avg', 'fe__cycles_stalled_cmd_wfi_queue_sync.avg', 'fe__output_ops_cmd_go_idle_queue_sync.sum'
print('frames, ms:', ' '.join('%.2f' % x for v in ms.values() for x in v))
print('of the frame: the card at work %.0f %%, its front end waiting for a drain %.0f %%, %.0f drains, %.0f draws, %.0f dispatches | shader units: pixels %.0f %%, compute %.0f %%, active but not full %.0f %%, so empty %.0f %% | instructions %.0f %% of what they can, textures %.0f %%, memory %.0f %%, over PCIe %.1f MB in, %.1f out' % (
    f(A), f(WFI), f(IDLE), f('fe__draw_count.sum'), f('gr__dispatch_count.sum'), f('warps_active_shader_ps_realtime.avg.pct'), f('warps_active_shader_cs_realtime.avg.pct'), f('warps_inactive_sm_active_realtime.avg.pct'),
    100 - f('warps_active_shader_ps_realtime.avg.pct') - f('warps_active_shader_cs_realtime.avg.pct') - f('warps_inactive_sm_active_realtime.avg.pct') - f('warps_active_shader_vtg_realtime.avg.pct'),
    f('sm__inst_executed_realtime.avg.pct'), f('l1tex__throughput'), f('dramc__throughput'), f('pcie__write_bytes.sum') / 1e6, f('pcie__read_bytes.sum') / 1e6))
R = read('GPUTRACE_REGIMES.xls'); H = R[0]; rows = R[1:]
# first each name once, with a column for each frame, then every single step (its value in all the columns): only those are counted
rows = rows[len(set(r[0] for r in rows)):]; print(len(rows), 'steps in all the frames')
def col(key):
    return [i for i, h in enumerate(H) if key in h]
C = {k: col(v) for k, v in dict(cyc='gpc__cycles_elapsed.avg', act=A, wfi='fe__cycles_stalled_cmd_wfi_queue_sync.sum', idle=IDLE, draws='fe__draw_count.sum', disp='gr__dispatch_count.sum', sm='sm__inst_executed_realtime.avg.pct', ps='warps_active_shader_ps_realtime.avg.pct', inst='sm__inst_executed_realtime.sum').items()}
C['cyc'] = [i for i in C['cyc'] if 'per_second' not in H[i]]
if rows:
    print('columns that tell a time:', sorted({h for h in H if 'time' in h.lower() and 'realtime' not in h})[:6])
    clk = f('gpc__cycles_elapsed.avg.per_second') * 1e3; out = []
    v = lambda r, k: np.nanmedian([num(r[i]) for i in C[k] if i < len(r)] or [np.nan])
    for r in rows:
        out.append((r[0], v(r, 'cyc') / clk, v(r, 'wfi') / (2191e3), v(r, 'idle'), v(r, 'draws'), v(r, 'disp'), v(r, 'sm'), v(r, 'ps')))
    out.sort(key=lambda x: -np.nan_to_num(x[1]))
    print('%-78s %8s %8s %7s %6s %5s %6s %6s' % ('name', 'ms', 'wait ms', 'drains', 'draws', 'disp', 'instr%', 'pixel%'))
    for o in out[:N]:
        print('%-78s %8.3f %8.3f %7.0f %6.0f %5.0f %6.1f %6.1f' % (o[0][:78], *o[1:]))
if rows:                                                    # the same steps of every frame together, and which unit of the card is the busiest in each
    units = {'instructions': 'sm__inst_executed_realtime.avg.pct', 'colour out': 'crop__throughput', 'depth': 'zrop__throughput', 'pixels': 'prop__throughput', 'raster': 'raster__throughput', 'textures': 'l1tex__throughput', 'level 2': 'lts__throughput',
             'memory': 'dramc__throughput', 'vertices': 'vaf__throughput', 'triangles': 'pes__throughput', 'fetch': 'pda__throughput'}
    U = {k: col(x) for k, x in units.items()}; P = col('warps_active_shader_ps_realtime.avg.pct'); S = col('warps_active_shader_cs_realtime.avg.pct'); V = col('warps_active_shader_vtg_realtime.avg.pct'); I = col('warps_inactive_sm_active_realtime.avg.pct')
    m = lambda r, c: np.nanmedian([num(r[i]) for i in c if i < len(r)] or [np.nan]); G = collections.OrderedDict(); n = len(next(iter(ms.values())))
    for r in rows:
        k = re.sub(r', \d+ draws', '', r[0]); G.setdefault(k, []).append((m(r, C['cyc']) / clk, r))
    print('\nby kind of step, a frame:'); print('%-62s %6s %7s %7s %6s | %5s %5s | %s' % ('', 'times', 'ms', 'drains', 'draws', 'full%', 'empty', 'the three busiest units, per cent of what they can'))
    total = 0
    for k, l in sorted(G.items(), key=lambda q: -sum(x[0] for x in q[1])):
        w = np.array([x[0] for x in l]); t = w.sum() / n; total += t; av = lambda c: float(np.nansum([a * m(r, c) for a, r in l]) / w.sum()) if w.sum() else np.nan
        if t < .012: continue
        busy = sorted(((av(c), u) for u, c in U.items() if c), reverse=True)[:3]
        print('%-62s %6.1f %7.3f %7.1f %6.0f | %5.0f %5.0f | %s' % (k[:62], len(l) / n, t, sum(m(r, C['idle']) for _, r in l) / n, sum(m(r, C['draws']) for _, r in l) / n, av(P) + av(S) + av(V), 100 - av(P) - av(S) - av(V) - av(I), ', '.join('%s %.0f' % (u, b) for b, u in busy)))
    said = lambda r: int((re.search(r', (\d+) draws', r[0]) or [0, 0])[1])
    print('draws by the names, a frame: ' + ', '.join('%s %d' % (k[5:45], sum(said(r) for _, r in l) / n) for k, l in G.items() if sum(said(r) for _, r in l) / n > 20))
    print('all steps with a name: %.2f ms of %.2f' % (total, np.nanmedian(np.concatenate(list(ms.values())))))
