"""Automatic runs on the Steam Deck, started from the PC: as k2xauto.py, but there.

    py -3.14 kb/tools/k2xdeck.py run NAME [--set KZ_A=1,KZ_B=2] [--settings fps=60] [--seconds 20] [--views still,swing,fire] [--save heavy-level2] [--gpu auto]
    py -3.14 kb/tools/k2xdeck.py show NAME [NAME ...]      what the runs measured: when frames were really shown (gamescope says so)
    py -3.14 kb/tools/k2xdeck.py setup                     the script that plays there, and the kept saves

Only when the user has said that the Deck is free: nobody can see from here whether somebody holds it. Needs `ssh deck`, Game Mode, and the test app in Steam's library (docs/steam-deck.md).
The app is started through Steam, so gamescope shows it as any game. It plays on a copy of the saves. What comes back: <captures>/deck/NAME.json, .log, .pace"""
import argparse
import json
import os
import re
import struct
import subprocess
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT, SAVES = os.path.join(HERE, 'captures', 'deck'), os.path.join(HERE, 'captures', 'saves')
APP, THERE = 'K2XPC-BTD-test-x86_64.AppImage', 'K2XPC-BTD/auto'
SSH = ['ssh', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=8', 'deck']
SESSION = 'export XDG_RUNTIME_DIR=/run/user/1000 DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus DISPLAY=:0; '
ROW = np.dtype([('kind', '<u4'), ('frame', '<u4'), ('a', '<u8'), ('b', '<u8'), ('c', '<u8'), ('d', '<u8'), ('e', '<u8')])


def ssh(command, limit=30, data=None):
    r = subprocess.run(SSH + [command], capture_output=True, text=True, timeout=limit, input=data)
    if r.returncode == 255:
        sys.exit('the Deck does not answer: ' + r.stderr.strip()[:200])
    return r.stdout.strip()


def awake(limit):
    """Waits until the Deck answers (seconds; 0: does not wait). Its sleep is the user's: nothing here keeps it awake, and nobody asks for its sleep timer to be off. They are told when it has to be woken, and this finds it."""
    t0, told = time.time(), False
    while subprocess.run(SSH + ['true'], capture_output=True).returncode:
        if time.time() - t0 >= limit:
            sys.exit('the Deck does not answer' + (' after %d s' % limit if limit else ''))
        if not told:
            told = True
            print('the Deck sleeps: waiting until it is awake', flush=True)
        time.sleep(4)
    if told:
        time.sleep(8)                                             # Steam and the network are up a little after the first answer
        print('awake at', time.strftime('%H:%M:%S'), flush=True)


def shortcut():
    """The number Steam starts the test app by: from its list of games that are not Steam's."""
    raw = subprocess.run(SSH + ['cat ~/.local/share/Steam/userdata/*/config/shortcuts.vdf'], capture_output=True, timeout=30).stdout
    for part in raw.split(b'\x02appid\x00')[1:]:
        if APP.encode() in part[4:].split(b'\x08\x08')[0]:
            return struct.unpack('<I', part[:4])[0] << 32 | 0x02000000
    sys.exit('the test app is not in Steam\'s library')


def setup():
    ssh('mkdir -p %s/saves %s/out' % (THERE, THERE))
    subprocess.run(['scp', '-q', os.path.join(HERE, 'kb', 'tools', 'linux', 'deck', 'deckrun.py'), 'deck:%s/deckrun.py' % THERE], check=True)
    for s in ('heavy-level2', 'corinth-sands', 'blood-meridian'):
        subprocess.run(['scp', '-q', '-r', os.path.join(SAVES, s), 'deck:%s/saves/' % THERE], check=True)
    print(ssh('ls -la %s %s/saves' % (THERE, THERE)))


# What paces the frames is at AUTO in a run unless it is told otherwise (the frame rate, too, since 2026-12-31: the user's UNCAPPED went unnoticed through nine runs). Everything not named here comes from the user's own settings on the Deck: on 2026-12-30 those had FRAME RESERVE 100 and LEAD 5, and a whole series was measured with them
PACING = {'fps': '0', 'frames_ahead': '0', 'input_wait': '0', 'frame_reserve': '0', 'refresh_lead': '0', 'input_delay': '0'}


ROUTES = {'blast': 'route-canisters', 'balcony': 'route-balcony', 'spikes': 'route-spikes', 'blood-fight': 'route-blood-fight', 'stress': 'route-stress'}      # the known good ones and the save each begins from: docs/test-scenes.md


def run(a):
    if os.environ.get('K2X_DECK') != 'agreed':                    # the user had to switch the Deck off by force on 2027-01-01
        sys.exit('no runs on the Deck without the user\'s word for this series: issues/deck-black-after-tests.md. When they have agreed: K2X_DECK=agreed, and --wait 7200 to wait until they have woken it')
    awake(a.wait)
    if 'route' in a.views.split(',') and ROUTES.get(a.route) != a.save:
        sys.exit('the route %s begins from the save %s, not %s: docs/test-scenes.md' % (a.route, ROUTES.get(a.route, '? (not a known good one)'), a.save))
    if ssh('pgrep -x K2XPC >/dev/null || pgrep -f "[S]teamLaunch AppId" >/dev/null; echo $?') == '0':
        sys.exit('a game runs on the Deck: left alone')
    number = shortcut()
    pairs = lambda t: dict(x.replace(';', ',').split('=', 1) for x in t.split(',') if x)      # KZ_GPU_PASSES=50;4;FILE: a switch with commas of its own
    job = {'skip': 8 if a.save in ('blood-meridian', 'route-blood-fight') else 0, 'name': a.name, 'set': pairs(a.set), 'settings': dict(PACING, **pairs(a.settings)), 'seconds': a.seconds, 'views': a.views.split(','), 'save': a.save, 'gpu': a.gpu, 'player': a.player, 'jobs': a.jobs, 'program': a.program, 'pin': a.pin, 'route': a.route + '.route', 'cores': [int(x) for x in a.cores.split(',') if x], 'nice': a.nice}
    ssh('rm -f %s/out/%s.json' % (THERE, a.name))                 # an earlier run of that name is not this one's result
    ssh('cat > %s/next.json' % THERE, data=json.dumps(job))
    ssh(SESSION + 'timeout 15 steam steam://rungameid/%d >/dev/null 2>&1 < /dev/null' % number)
    limit, t0, seen = 300 + (a.seconds + 5) * len(job['views']), time.time(), False
    while time.time() - t0 < limit:
        time.sleep(5)
        state = ssh('ls %s/out/%s.json 2>/dev/null; ls %s/next.json 2>/dev/null' % (THERE, a.name, THERE))
        seen |= 'next.json' not in state
        if a.name + '.json' in state:
            break
        if not seen and time.time() - t0 > 60:
            ssh('mv %s/next.json %s/not-started.json' % (THERE, THERE))
            sys.exit('Steam did not start the test app')
    else:
        sys.exit('no result after %d s' % limit)
    for _ in range(8):                                              # the app ends by itself. Once (2027-01-01) its wrapper stayed when the game had long ended, and Steam thought that a game ran
        if ssh('pgrep -f "[S]teamLaunch AppId" >/dev/null; echo $?') != '0':
            break
        time.sleep(2)
    else:
        ssh('pgrep -x K2XPC >/dev/null || pkill -TERM -f "^/home/deck/Applications/%s"' % APP)      # ours, and only when no game is left in it
        print('the test app had to be closed by hand')
    os.makedirs(OUT, exist_ok=True)
    for kind in ('json', 'log', 'pace') + (('waits',) if a.jobs else ()):
        subprocess.run(['scp', '-q', 'deck:%s/out/%s.%s' % (THERE, a.name, kind), OUT], check=False)
    r = json.load(open(os.path.join(OUT, a.name + '.json'), encoding='utf-8'))
    print(a.name, 'ok' if r['ok'] else 'NOT OK: ' + r.get('why', ''), '%.0f s' % (time.time() - t0))
    show([a.name])


def show(names):
    for n in names:
        r = json.load(open(os.path.join(OUT, n + '.json'), encoding='utf-8'))
        raw = open(os.path.join(OUT, n + '.pace'), 'rb').read()
        rows = np.frombuffer(raw[:len(raw) // ROW.itemsize * ROW.itemsize], ROW)
        shown, calls = rows[rows['kind'] == 4], rows[rows['kind'] == 1]
        print('%-10s graphics clock at the end of each view: %s' % (n, ', '.join(v.get('gpu_level', '?') for v in r['stretches'])))
        log = open(os.path.join(OUT, n + '.log'), encoding='utf-8', errors='replace').read() if os.path.exists(os.path.join(OUT, n + '.log')) else ''
        print('%-10s the game: %s' % (n, '; '.join(x.strip() for x in re.findall(r'port settings: (\d+x\d+.*?), post effects|gpu: (\d+ samples.*)', log) for x in x if x)))   # the user's own, copied at each start: runs with others do not compare
        print('%-10s the Deck during the game: %s' % (n, '; '.join('%s Hz, limit %s, tearing %s' % tuple(v.get('screen', {}).get(k, '?') for k in ('hz', 'limit', 'tearing')) for v in r['stretches'])))
        for v in r['stretches']:
            cut = lambda t: np.sort(t[(t >= v['from'] + 5 * 10**8) & (t < v['to'])].astype(np.int64))
            print('%-10s %-6s' % (n, v['view']), end='')
            for what, t in (('presented', cut(calls['d'])), ('SHOWN', cut(shown['a']))):
                d = np.diff(t) / 1e6
                d = d[d > 0.01]
                if len(d) < 30:
                    print(' | %s: %d frames' % (what, len(d)), end='')
                    continue
                mid = np.median(d)
                print(' | %s: average %5.1f fps, 1 %% %5.1f, longest %5.1f ms, off the middle (%.2f ms) by over 2 ms %4.1f %%' % (what, 1000 / d.mean(), 1000 / np.percentile(d, 99), d.max(), mid, 100 * (np.abs(d - mid) > 2).mean()), end='')
            g = np.array([x for x in r.get('gpu', []) if v['from'] <= x[0] < v['to']])
            print(' | GPU %4.0f MHz, %3.0f %% busy' % (np.median(g[:, 1]), g[:, 2].mean()) if len(g) else '', end='')
            print(', %.1f W, processor %4.0f MHz (highest %4.0f)' % (g[:, 3].mean(), np.median(g[:, 4]), np.median(g[:, 5])) if len(g) and g.shape[1] > 3 else '')
            t = v.get('threads')
            if t:
                print('           threads busy, of 8: %.2f in all; %s' % (sum(x[1] for x in t), ', '.join('%s %.0f %%' % (x[0], 100 * x[1]) for x in t[:16])))


ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
sub = ap.add_subparsers(dest='what', required=True)
q = sub.add_parser('run')
q.add_argument('name')
q.add_argument('--set', default='')
q.add_argument('--wait', type=int, default=0, help='seconds to wait until the Deck is awake')
q.add_argument('--settings', default='')
q.add_argument('--seconds', type=float, default=20)
q.add_argument('--views', default='still,swing')
q.add_argument('--save', default='heavy-level2')
q.add_argument('--route', default='blast', help='which one the view "route" plays: blast (save route-canisters), balcony (route-balcony), spikes (route-spikes); "--views route,still" also measures the view it ends in')
q.add_argument('--player', action='store_true', help='the build without tools for development')
q.add_argument('--cores', default='', help='the game on these processors only, from the first view on: 0,1,2,3,4,5 leaves one core (6 and 7 are its halves) to the compositor')
q.add_argument('--nice', type=int, default=0, help='all threads of the game that much further back in the queue (1 to 19), from the first view on')
q.add_argument('--pin', default='', choices=['', 'main', 'both', 'pair'], help='every 9 s, by turns, the main thread gets a core of its own (deckrun.py, PINS); then: k2xdeckpins.py')
q.add_argument('--program', default='', choices=['', 'up', 'prs', 'lean', 'rel', 'uprel'], help='uprel: the author\'s 1.3.1 as an AppImage in ~/K2XPC-up131; rel: a release\'s AppImage in ~/K2XPC-BTD-reltest; up: the author\'s version, prs: the pull requests, lean: those and what is being tried on top; all with the author\'s game code and without our switches')
q.add_argument('--jobs', action='store_true', help='every job of the SPUs and every wait as well: <captures>/deck/NAME.waits')
q.add_argument('--gpu', default='', help='the graphics clock of this run: auto or MHz (200 to 1600); else as the user has it. Put back after it')
sub.add_parser('show').add_argument('names', nargs='+')
sub.add_parser('setup')
sub.add_parser('wait', help='until the Deck is awake').add_argument('seconds', type=int, nargs='?', default=7200)
o = ap.parse_args()
if o.what == 'run':
    if not re.fullmatch(r'[\w-]+', o.name):
        sys.exit('letters, numbers and - only: ' + o.name)
    run(o)
elif o.what == 'wait':
    awake(o.seconds)
elif o.what == 'show':
    show(o.names)
else:
    setup()
