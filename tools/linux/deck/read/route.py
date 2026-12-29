"""The canisters' route on the Deck (k2xdeck.py run NAME --views route,..): refreshes missed on the way, and in seconds 26 to 33 with the explosion.  py -3.14 route.py RUN [RUN ..]"""
import json, sys
import numpy as np
ROW = np.dtype([('kind', '<u4'), ('frame', '<u4'), ('v', '<u8', 5)])
for n in sys.argv[1:]:
    raw = open('../captures/deck/%s.pace' % n, 'rb').read(); r = np.frombuffer(raw[:len(raw) // ROW.itemsize * ROW.itemsize], ROW); s = json.load(open('../captures/deck/%s.json' % n))['stretches'][0]; a, b = s['from'] / 1e9, s['to'] / 1e9
    x = np.sort(r[r['kind'] == 4]['v'][:, 0].astype(np.int64)) / 1e9; d = np.diff(x) * 1e3; m = (x[1:] >= a) & (x[1:] < b); e = d[(x[1:] >= a + 26) & (x[1:] < a + 33)]; q = r[r['kind'] == 6]; w = (q['v'][:, 0] / 1e9 >= a) & (q['v'][:, 0] / 1e9 < b)
    print('%-8s route: missed %2d | seconds 26 to 33: %3d pictures, missed %2d, 1 %% low %4.1f, 0.1 %% low %4.1f, longest %.1f ms | power %.1f W | by second: %s' % (n, (d[m] > 25).sum(), len(e), (e > 25).sum(), 1000 / np.percentile(e, 99), 1000 / np.percentile(e, 99.9), e.max(),
          np.median(q['v'][w][:, 3]) / 1e3 if w.any() else 0, ' '.join('%d:%d' % (k, c) for k in range(38) for c in [int(((d > 25) & (x[1:] >= a + k) & (x[1:] < a + k + 1)).sum())] if c)))
