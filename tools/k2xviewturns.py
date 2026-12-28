"""A run of several views in which a test switch goes on and off every two seconds: each view by itself, before any limiter.

    py -3.14 kb/tools/k2xviewturns.py RUN [RUN ...]        runs of k2xauto.py --views smoky,slow,swing,fire --seconds 36; on while gcm_time_ns() / 2e9 is odd

smoky: standing still; slow: turning at up to 12 degrees a second; swing: up to 49; fire: turning and shooting. The first 60 ms of each turn are left out. Written 2026-12-27 (the user: slower rotations and static views as well)."""
import json, os, sys
import numpy as np
if len(sys.argv) < 2: sys.exit(__doc__)
AUTO = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'captures', 'auto')
print('%-10s %-7s %-4s %6s %5s %5s %6s %8s %8s %10s' % ('run', 'view', '', 'frames', 'avg', '1%', '0.1%', 'longest', 'change', '>5.5ms /s'))
for n in sys.argv[1:]:
    t = np.fromfile(os.path.join(AUTO, n + '.flips'), '<u8').astype(np.int64); d = np.diff(t) / 1e6; e = t[1:]; slot = e // 2000000000 % 2; into = e % 2000000000 / 1e6; ch = np.abs(np.r_[0, np.diff(d)])
    for v in json.load(open(os.path.join(AUTO, n + '.json')))['stretches']:
        for on, w in ((0, 'off'), (1, 'on')):
            q = (e >= v['from']) & (e < v['to']) & (slot == on) & (into > 60); y = d[q]
            if len(y) > 200: print('%-10s %-7s %-4s %6d %5.0f %5.0f %6.0f %8.1f %8.2f %10.1f' % (n, v['view'], w, len(y), 1000 / y.mean(), 1000 / np.percentile(y, 99), 1000 / np.percentile(y, 99.9), y.max(), np.percentile(ch[q], 99), (y > 5.5).sum() / (y.sum() / 1e3)))
