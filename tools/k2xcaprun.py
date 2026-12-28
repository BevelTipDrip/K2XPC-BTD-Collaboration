"""Runs at a frame limit, view by view: the present call (what RTSS's graph shows) and the monitor's refreshes. From the KZ_PACE_LOG files of k2xauto.py's runs.

    py -3.14 kb/tools/k2xcaprun.py RUN [RUN ...]     made with KZ_PACE_LOG=<captures>/auto/RUN.pace in the environment

call, monitor: 1 % and 0.1 % low, share of the times over 4.6 ms. How evenly things move and how late they are seen: k2xseen.py. With a variable refresh rate (G-Sync) a refresh comes with each frame. Written 2026-12-28 (even-pace).
"""
import json, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode = True
import k2xscreen as S
if len(sys.argv) < 2 or sys.argv[1] in ('-h', '--help'): sys.exit(__doc__)
def low(t): d = np.diff(t) / 1e6; return '%4.0f %4.0f %5.1f %%' % (1000 / np.percentile(d, 99), 1000 / np.percentile(d, 99.9), 100 * (d > 4.6).mean()) if len(d) > 100 else '   -    -       -'
print('%-10s %-6s %5s | %-17s | %-17s | %-17s' % ('run', 'view', 'fps', 'drawn 1%  0.1%', 'call 1%  0.1%', 'monitor 1%  0.1%'))
for n in sys.argv[1:]:
    raw = open(os.path.join(S.AUTO, n + '.pace'), 'rb').read(); r = np.frombuffer(raw[:len(raw) // S.T.itemsize * S.T.itemsize], S.T); f, v = (r[r['kind'] == k] for k in (1, 2)); i64 = lambda x: x.astype(np.int64); call, flip, vt = i64(f['d']), i64(f['a']), i64(v['a'])
    for z in json.load(open(os.path.join(S.AUTO, n + '.json')))['stretches']:
        cut = lambda t: t[(t >= z['from'] + 5e8) & (t < z['to'])]; c = cut(call)
        print('%-10s %-6s %5.0f | %s | %s | %s' % (n, z['view'], 1e9 * (len(c) - 1) / (c[-1] - c[0]), low(np.sort(cut(flip))), low(c), low(cut(vt))))
