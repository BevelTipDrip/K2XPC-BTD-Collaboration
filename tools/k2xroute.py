"""A route that somebody played, to be played again by the test script: the same way, view and shots.

    py -3.14 kb/tools/k2xplay.py --package test-stock --route NAME      records it (KZ_ROUTE_SAVE) into <captures>/routes/NAME.raw and trims it to NAME.route
    py -3.14 kb/tools/k2xauto.py run X --views route/NAME               plays it from the same checkpoint (KZ_ROUTE), then stands still for --seconds
    py -3.14 kb/tools/k2xroute.py NAME [--until SECONDS]                trims NAME.raw again

Only test versions of the game have the two switches (feature/particle-stock, kbm.cpp). The route starts just before the player first moves, turns or presses something, and ends at Escape or with the last thing they did.
Lines: "m seconds x y z yaw pitch", "k seconds key down"."""
import math
import os
import sys

HERE = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ROUTES = os.path.join(HERE, 'captures', 'routes')
LEAVE_OUT = {1, 62, 66, 67, 87, 56, 0x138, 15, 0x15B, 0x15C, 91, 92}     # scan codes: Escape, F4 (the user quits with Alt+F4), F8, F9, F11, Alt, Tab, Windows


def trim(name, until=None, pause=0.5):
    rows = [l.split() for l in open(os.path.join(ROUTES, name + '.raw'), encoding='utf-8') if l.count(' ') in (3, 6)]
    places = [(float(r[1]), *map(float, r[2:])) for r in rows if r[0] == 'm']
    if len(places) < 50:
        return 'the route has no places: was the level loaded?'
    keys = [(float(r[1]), int(r[2]), int(r[3])) for r in rows if r[0] == 'k' and float(r[1]) >= places[0][0]]
    moved = lambda a, b: math.dist(a[1:3], b[1:3]) > .05 or abs(a[4] - b[4]) > .3 or abs(a[5] - b[5]) > .3
    acts = [b[0] for a, b in zip(places, places[1:]) if moved(a, b)] + [k[0] for k in keys if k[1] not in LEAVE_OUT and k[2]]
    jump = [b[0] for a, b in zip(places, places[1:]) if math.dist(a[1:3], b[1:3]) > 3]       # put somewhere else: a level loaded (not by the view: a quick turn of the mouse is 60 degrees from one look to the next)
    if jump:
        acts = [t for t in acts if t > jump[-1] + .1]
    if not acts:
        return 'nobody moved'
    first = [b[0] for a, b in zip(places, places[1:]) if moved(a, b) and b[0] >= min(acts) and b[0] > places[0][0] + 1] + [k[0] for k in keys if k[1] >= 0x200 and k[2] and k[0] >= min(acts)]      # keys alone may still be the menu's
    start = min(first or acts) - pause
    escape = [k[0] for k in keys if k[1] == 1 and k[2] and k[0] > start + 1]
    end = min([max(acts) + pause] + escape[:1] + ([start + until] if until else []))
    out = [r for r in rows if start <= float(r[1]) <= end and not (r[0] == 'k' and int(r[2]) in LEAVE_OUT)]
    with open(os.path.join(ROUTES, name + '.route'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(' '.join([r[0], '%.3f' % (float(r[1]) - start)] + r[2:]) for r in out) + '\n')
    shots = [k[0] - start for k in keys if k[1] == 0x200 and k[2] and start <= k[0] <= end]
    way = sum(math.dist(a[1:3], b[1:3]) for a, b in zip(places, places[1:]) if start <= a[0] <= end)
    return 'route %s: %.1f s, %.0f m, %d shots%s' % (name, end - start, way, len(shots), ', the first after %.1f s' % shots[0] if shots else '')


if __name__ == '__main__':
    if len(sys.argv) < 2 or sys.argv[1].startswith('-'):
        sys.exit(__doc__)
    print(trim(sys.argv[1], float(sys.argv[sys.argv.index('--until') + 1]) if '--until' in sys.argv else None))
