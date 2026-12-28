"""A run of k2xdeck.py --pin: the frames while the threads were placed against those while they were free, within one run. Shown: when a frame was on the screen.

    py -3.14 kb/tools/k2xdeckpins.py NAME [NAME ...]

busy: processor time a frame of the threads that matter, ms. Shorter with the same work: the thread ran faster. The first second after each change is left out. Written 2026-12-28."""
import json
import os
import sys

import numpy as np

if len(sys.argv) < 2 or sys.argv[1].startswith('-'):
    sys.exit(__doc__)
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'captures', 'deck')
ROW = np.dtype([('kind', '<u4'), ('frame', '<u4'), ('a', '<u8'), ('b', '<u8'), ('c', '<u8'), ('d', '<u8'), ('e', '<u8')])
for n in sys.argv[1:]:
    r, raw = json.load(open(os.path.join(OUT, n + '.json'), encoding='utf-8')), open(os.path.join(OUT, n + '.pace'), 'rb').read()
    rows = np.frombuffer(raw[:len(raw) // ROW.itemsize * ROW.itemsize], ROW)
    shown = np.sort(rows['a'][rows['kind'] == 4].astype(np.int64))
    for v in r['stretches']:
        p = v.get('pins') or []
        for on in (False, True):
            d, busy, frames = [], {}, 0
            for (t0, o, th0), (t1, _, th1) in zip(p, p[1:]):
                if o != on:
                    continue
                s = shown[(shown >= t0 + 10**9) & (shown < t1)]
                d.append(np.diff(s) / 1e6)
                frames += ((shown >= t0) & (shown < t1)).sum()
                for k, (name, x) in th1.items():
                    busy[name] = busy.get(name, 0) + x - th0.get(k, [name, 0])[1]
            if not d or not frames:
                continue
            d = np.concatenate(d)
            d = d[d > 0.01]
            say = ', '.join('%s %.2f' % (k, 1000 * busy.get(k, 0) / frames) for k in ('main', 'gpu queue', 'gpu recorder')) + ', SPU workers %.1f' % (1000 * sum(x for k, x in busy.items() if k.startswith('SPURS')) / frames)
            print('%-9s %-6s %-6s %5d frames, average %5.1f fps, 1 %% %5.1f, longest %5.1f ms, over 25 ms: %4.1f %% | busy a frame: %s' % (n, v['view'], 'placed' if on else 'free', len(d), 1000 / d.mean(), 1000 / np.percentile(d, 99), d.max(), 100 * (d > 25).mean(), say))
