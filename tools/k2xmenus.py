"""k2xmenus.py NAME ..: how fast a run of k2xauto.py went in menus, loading screens and films, how long the level took to load, and the first frames of play after each menu.

Frame times are the game's flips (NAME.flips); the log's clock (15 ms fine) is laid on them by its lines "last 300 frames .. flip N". What is play and what a menu goes by the log's lines "frame rate: .. in menus and
while loading" and "as chosen again"; a run without the limit (KZ_MENU_FPS=0) has none and is parted at "kbm: play" alone. Loading: from the save's short read, when CONTINUE is chosen, to "kbm: play".
"""
import re
import sys

import numpy as np

for name in sys.argv[1:]:
    f = np.fromfile('../captures/auto/%s.flips' % name, '<u8').astype(np.int64)
    marks, clock, chosen, play = [], [], None, None
    for line in open('../captures/auto/%s.log' % name, encoding='utf-8', errors='replace'):
        head = line.split(None, 1)
        if not head or not head[0].isdigit():
            continue
        t = int(head[0])
        if (m := re.search(r'last 300 frames.*flip (\d+)', line)):
            clock.append((t, int(m[1])))
        elif (m := re.search(r'\] frame rate: (.*)', line)):
            marks.append((t, 'play' if 'chosen' in m[1] else 'menu' if 'menus' in m[1] else 'cut scene'))
        elif play is None and re.search(r'CHECKPNT\.DAT, 344 bytes', line):
            chosen = t
        elif play is None and 'kbm: play' in line:
            play = t
    off = np.median([f[n - 1] / 1e6 - t for t, n in clock if n <= len(f)])
    ms = f / 1e6 - off
    print('%s: loaded in %.1f s' % (name, (play - chosen) / 1000 if play and chosen else float('nan')))
    if not marks:
        marks = [(play, 'play')]
    edges = [(ms[0], 'start')] + marks + [(ms[-1], '')]
    for (a, what), (b, _) in zip(edges, edges[1:]):
        t = ms[(ms >= a - 8) & (ms < b - 8)]
        d = np.diff(t)
        if len(d) > 5:
            print('  %6.1f s  %-10s %6d frames in %5.1f s: %6.1f a second, 1 %% low %6.1f, longest %6.1f ms%s' % (a / 1000, what, len(d), d.sum() / 1000, 1000 * len(d) / d.sum(), 1000 / np.percentile(d, 99), d.max(),
                  ' | first 24: ' + ' '.join('%.1f' % x for x in d[:24]) if what == 'play' and a > (play or 0) + 1000 else ''))
