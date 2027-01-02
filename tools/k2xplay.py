"""Starts K2XPC for playing, with the saves and settings of the player package; frame times and log stay in memory until the game ends.

    py -3.14 kb/tools/k2xplay.py                  our build (branch work, on upstream 1.1.0) with all our switches, without the even pace
    py -3.14 kb/tools/k2xplay.py --pace           the same with the even pace, at most 230 frames a second (below a limiter at 237)
    py -3.14 kb/tools/k2xplay.py --plain          upstream's 1.1.0 as it is, to compare with (its package differs only in the stamp of the game code)
    py -3.14 kb/tools/k2xplay.py --series         the series for upstream as it is on the fork
    py -3.14 kb/tools/k2xplay.py [--package PACKAGE] [--set KZ_A=1,KZ_B=2] [--also KZ_C=3] [--name NAME]

Our build is <workspace>/K2XPC-BTD-Collaboration/build/package/K2XPC, the others are in <workspace>/K2XPC-upstream/build/package. Ends with the lows of every 15 s: as the game makes them, and at the monitor (KZ_PACE_LOG,
k2xscreen.py) where the package can tell. Before the first time on a day it copies the saves and settings to <captures>/userdata-<date>.
Files: <captures>/frames/NAME-<date-time>.flips (every flip's time, ns), <captures>/logs/NAME-<date-time>.log. For the user: it starts the game.
Written 2026-12-24 (upstream-contributions), our build since 2026-12-25. Needs numpy.
"""
import argparse
import glob
import os
import shutil
import subprocess
import sys
import time

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import k2xauto as A
import k2xcpu as C
import k2xroute as R
import k2xscreen as K  # noqa: E402

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ALL = ('KZ_ASIDE=1,KZ_RAY_SPLIT=32,KZ_LIGHTS_EARLY=1,KZ_RAY_MEMORY=33,KZ_PARTICLE_FEEDERS=2,KZ_FRAMES_AHEAD=2,KZ_SKIN=1,KZ_LIST_HALVES=4,KZ_DECALS_FIRST=1,KZ_PARTICLES_BEFORE=2,'
       'KZ_QUEUE_STAGES=1,KZ_STAGES_CORE=5,KZ_TICK_SPREAD=16,KZ_VISIBLE=1,KZ_HZB=1,KZ_TASK_SLOTS=1,KZ_SOUND_RAYS=33,KZ_PARTICLE_VERTEX=1,KZ_PHYSICS_FIRST=0,'
       'KZ_LIGHT_PROBES=1,KZ_PARTICLES_HALF=1,KZ_INDEX_KEEP=1,KZ_VERTEX_KEEP=2,KZ_VERTEX_VRAM=1,KZ_RAYS_NATIVE=1,KZ_PHYSICS_RAYS=1,KZ_COLLIDE=1,KZ_TRIANGLES=1,KZ_SHADOW_PARTS=3,KZ_PRESENT_THREAD=1')     # as measured one by one, docs/data/one-by-one-2026-12-26.txt (physics first: worse since the others are in; KZ_SOUND_RAYS only with b9a06c1 or later: before it effects pile up, card sound-rays)
NATIVE = ('KZ_ANIM_NATIVE=1,KZ_REVERB_NATIVE=1,KZ_SYNTH_NATIVE=1,KZ_UPDATE_NATIVE=1,KZ_GEOMETRY_NATIVE=1,KZ_FEEDER_NATIVE=1,KZ_VERTICES_NATIVE=1,KZ_PROBES_NATIVE=2,KZ_FORWARD_NATIVE=1,KZ_SHADOWS_NATIVE=1,KZ_PARTICLE_FEEDERS=1,'
          'KZ_RAYCAST_NATIVE=1,KZ_KDTREE_NATIVE=1,KZ_COLLIDE_WHOLE=1,KZ_INTEGRATE_NATIVE=1,KZ_MEMORY_AHEAD=1,KZ_VISIBILITY_NATIVE=1,KZ_QUEUE_DRAIN=1')     # the SPU programs written anew, as on the Deck: branch setup/all-native (docs/setup-all-native.md)
ap.add_argument('--native', action='store_true', help='everything of ours, with the SPU programs written anew: package play-native, branch setup/all-native')
ap.add_argument('--release', action='store_true', help='our release with the recorder still in it (package play-release, branch release/btd-0.1): its own defaults, and FRAMES AHEAD, FRAME RESERVE and the rest as chosen in the game\'s menu')
ap.add_argument('--cap', default='', help='the number of FRAME RATE: CUSTOM, as CUSTOM CAP in the launcher sets it: 30 to 1000, such as 59.997. In the game choose CUSTOM then')
ap.add_argument('--package', default='work')
ap.add_argument('--set', default=ALL)
ap.add_argument('--also', default='')
ap.add_argument('--name', default='work')
ap.add_argument('--route', default='')                 # a name: the way, view and keys are kept for the test script (k2xroute.py); only test versions
ap.add_argument('--pace', action='store_true')
ap.add_argument('--no-pace', action='store_true', help='as without anything: the pace is off unless asked for')
ap.add_argument('--series', action='store_true')
ap.add_argument('--plain', action='store_true')
ap.add_argument('--upstream', action='store_true', help='plain upstream 1.1.1, on a copy of the saves and settings of its own (<captures>/play-1.1.1), so that nothing it writes reaches ours')
ap.add_argument('--next', action='store_true', help='as without it: the ordinary build is on upstream 1.1.2 now')
ap.add_argument('--same-spot', action='store_true', help='starts from the last checkpoint of --next, on a copy made anew each time (<captures>/play-same-spot): to compare versions at one place; what is saved there is thrown away')
ap.add_argument('--save', default='', help='starts from a save kept in <captures>/saves, on a copy made anew each time (<captures>/play-save): your own checkpoint stays as it is, and what is saved there is thrown away')
ap.add_argument('--no-record', action='store_true', help='without the recording of the last minutes')
ap.add_argument('--program', nargs='+', help='another program in place of the game, to test this script')
ap.add_argument('--ticks', action='store_true', help='the test version that notes where the main thread is inside every logic tick over 5 ms (<captures>/stacks/NAME-ticks.txt; read with k2xticks.py)')
ap.add_argument('--god', action='store_true', help='GOD MODE and endless ammunition, from your own checkpoint, on a copy made anew each time (<captures>/play-god): your settings and your save stay as they are, and what is saved there is thrown away')
ap.add_argument('--test', action='store_true', help='as --release, but the version that is being tried just now (package play-names)')
ap.add_argument('--work', action='store_true', help='the build of 2026-12-28 (branch work) with the switches of that time; until 2027-01-02 that was what started without an option')
a = ap.parse_args()
if not (a.work or a.release or a.native or a.series or a.plain or a.upstream or a.next or a.ticks or a.package != 'work' or a.set != ALL):
    a.test = True                               # without an option: the version we play now
if a.test:
    a.release, a.name = True, 'test' if a.name == 'work' else a.name
if a.ticks:
    a.package, a.name = 'test-capture', 'ticks'
if a.series:
    a.package, a.set, a.name = 'v110-17-pace-log', 'KZ_FRAMES_AHEAD=2,KZ_PARTICLES_BEFORE=0,KZ_DECALS_FIRST=0,KZ_TICK_SPREAD=0', 'series'
if a.native:
    a.package, a.set, a.name = 'play-native', ALL + ',' + NATIVE, 'native'
if a.release:
    a.package, a.set, a.name = 'play-names' if a.ticks or a.test else 'play-release', '', 'release' if a.name == 'work' else a.name      # with --ticks: the same version, built with the recorder of the ticks (branch test/ticks)
if a.pace:
    a.set, a.name = a.set + ',KZ_EVEN_PACE=1,KZ_CAP=230', a.name + '-pace'
a.set = ','.join(filter(None, (a.set, a.also)))
if a.plain:
    a.package, a.set, a.name = 'v110-game-stamp', '', 'plain'
if a.upstream:
    a.package, a.set, a.name = 'v111-plain', a.also, 'up111'
if a.next:                                      # (since 2026-12-27 the ordinary build is on upstream 1.1.2)
    print('--next is the ordinary build now.')
    a.next = False
if A.running():
    sys.exit('K2XPC is already running: close it first')
root = os.path.dirname(A.OUT)
up = os.path.join(A.WORK, 'K2XPC-upstream', 'build')
pack = A.PACKAGE if a.package == 'work' else os.path.join(up, 'package', a.package)
exe = os.path.join(pack, 'K2XPC.exe')
eboot = os.path.join(A.DISC, 'BCUS98116', 'USRDIR', 'EBOOT.elf')
for f in (exe, eboot, os.path.join(pack, 'game', 'k2xpc_game.dll')):
    if not os.path.isfile(f):
        sys.exit('not there: ' + f)
# our build: the shaders that the launcher has prepared for it. (Its first run here, 2026-12-25 03:21, had an empty cache of its own: 737 pipelines made in play, 423 stalls, 0.6 s)
cache = os.path.join(A.PACKAGE, 'userdata', 'gpu') if a.package == 'work' or a.package.startswith(('test-', 'play-native', 'play-release', 'play-names')) else os.path.join(up, 'play-gpu-1.1.1' if a.upstream else 'play-gpu')      # a test version of our build has the same shaders
if a.next:                                      # a copy of the prepared shaders, so that neither version spoils the other's
    cache, had = os.path.join(root, 'play-next', 'gpu'), cache
    if not os.path.isdir(cache):
        shutil.copytree(had, cache)
os.makedirs(cache, exist_ok=True)
env = dict(os.environ, KZ_DISC=A.DISC, KZ_PROGRAMS=os.path.join(pack, 'game', 'shaders', 'programs.bin'), KZ_GPU_CACHE=cache, KZ_FOCUS='1', KZ_LOG_TIME='1', KZ_FRAMES=A.PIPE)
for kv in filter(None, a.set.split(',')):
    k, v = kv.split('=', 1)
    env[k.strip()] = v.strip()
name = '%s-%s' % (a.name, time.strftime('%Y%m%d-%H%M%S'))
os.makedirs(os.path.join(root, 'frames'), exist_ok=True)
pace = env['KZ_PACE_LOG'] = os.path.join(root, 'frames', name + '.pace')      # only packages with the even pace write it
env.setdefault('KZ_BUGS', os.path.join(root, 'bugs'))   # F9: a picture and a recording of two frames
os.makedirs(env['KZ_BUGS'], exist_ok=True)
user, keep = os.path.join(A.PACKAGE, 'userdata'), os.path.join(root, 'userdata-' + time.strftime('%Y%m%d'))
if not a.program and not os.path.isdir(keep):   # the package may be of a newer K2XPC than the one the saves come from
    shutil.copytree(user, keep, ignore=shutil.ignore_patterns('gpu', 'dev_hdd1', '*.log', '*.txt.gz'))
    print('Saves and settings copied to ' + keep)
if a.upstream or a.next:                        # a newer version writes settings that ours does not know
    own = os.path.join(root, 'play-1.1.1' if a.upstream else 'play-next', 'userdata')
    if not os.path.isdir(own):
        shutil.copytree(user, own, ignore=shutil.ignore_patterns('gpu', 'dev_hdd1', '*.log', '*.txt.gz', 'bug_reports'))
        print('This version plays on a copy of your saves and settings: ' + own)
    user = own
if a.same_spot:
    spot, here = os.path.join(root, 'play-next', 'userdata', 'dev_hdd0'), os.path.join(root, 'play-same-spot', 'userdata')
    if not os.path.isdir(spot):
        sys.exit('no checkpoint of --next there: ' + spot)
    if os.path.isdir(os.path.dirname(here)):
        shutil.rmtree(os.path.dirname(here))
    shutil.copytree(user, here, ignore=shutil.ignore_patterns('gpu', 'dev_hdd0', 'dev_hdd1', '*.log', '*.txt.gz', 'bug_reports'))
    shutil.copytree(spot, os.path.join(here, 'dev_hdd0'))
    user = here
    print('Starts from the last checkpoint of --next, on a copy; what this session saves is thrown away.')
if a.save:
    spot, here = os.path.join(root, 'saves', a.save, 'dev_hdd0'), os.path.join(root, 'play-save', 'userdata')
    if not os.path.isdir(spot):
        sys.exit('no such save: %s. There are: %s' % (spot, ', '.join(sorted(os.listdir(os.path.join(root, 'saves'))))))
    if a.route and a.save == 'route-' + a.route:
        sys.exit('a route that starts from its own save: give it another name')
    if os.path.isdir(os.path.dirname(here)):
        shutil.rmtree(os.path.dirname(here))
    shutil.copytree(user, here, ignore=shutil.ignore_patterns('gpu', 'dev_hdd0', 'dev_hdd1', '*.log', '*.txt.gz', 'bug_reports'))
    shutil.copytree(spot, os.path.join(here, 'dev_hdd0'))
    user = here
    print('Starts from the save "%s", on a copy; what this session saves is thrown away.' % a.save)
if a.god:
    here = os.path.join(root, 'play-god', 'userdata')
    if os.path.isdir(os.path.dirname(here)):
        shutil.rmtree(os.path.dirname(here))
    shutil.copytree(user, here, ignore=shutil.ignore_patterns('gpu', 'dev_hdd1', '*.log', '*.txt.gz', 'bug_reports'))
    f, user = os.path.join(here, 'port_settings.txt'), here
    rest = [l for l in open(f, encoding='utf-8').read().splitlines() if not l.startswith(('cheat_god ', 'cheat_ammo '))] if os.path.isfile(f) else []
    with open(f, 'w', encoding='utf-8', newline='\n') as o:
        o.write('\n'.join(rest + ['cheat_god 1', 'cheat_ammo 1']) + '\n')
    print('GOD MODE, from your own checkpoint, on a copy; what this session saves is thrown away.')
if a.cap:                                       # this script goes past the launcher: its CUSTOM CAP, written as there
    cap = round(float(a.cap.replace(',', '.')) * 1000)
    if not 30000 <= cap <= 1000000:
        sys.exit('--cap: a number from 30 to 1000')
    f = os.path.join(user, 'port_settings.txt')
    rest = [l for l in open(f, encoding='utf-8').read().splitlines() if not l.startswith('custom_fps ')] if os.path.isfile(f) else []
    with open(f + '.tmp', 'w', encoding='utf-8', newline='\n') as o:
        o.write('\n'.join(rest + ['custom_fps %d' % cap]) + '\n')
    os.replace(f + '.tmp', f)
    print('CUSTOM is %g frames a second now: choose FRAME RATE: CUSTOM in the game.' % (cap / 1000))
flips = []
A.listen(flips)
time.sleep(0.2)
print('Playing %s (%s, %s). Quit the game as usual; the numbers come then.' % ('upstream 1.1.1 without our changes' if a.upstream else 'upstream 1.1.0 without our changes' if a.plain else 'our build on 1.1.2' if a.package == 'work' else 'a test version of our build' if a.package.startswith(('test-', 'play-native', 'play-release', 'play-names')) else 'the series for upstream', a.package, a.set or 'no switches'), flush=True)
if (a.package == 'work' or a.package.startswith(('test-', 'play-native', 'play-release', 'play-names'))) and not a.no_record:                   # the last minutes, with everything that anybody waited for: read with k2xwaits.py, k2xpath.py
    old = sorted(glob.glob(os.path.join(root, 'waits', 'play-*.waits')), key=os.path.getmtime)
    marked = [f for f in old if '-f8-' in f]
    for f in [f for f in old if f not in marked][:-2] + marked[:-15]:      # made by this script: whole recordings, 900 MB each (four to five minutes), the last three stay; those of F8, some 200 MB each, the last fifteen
        os.remove(f)
    print('F8 in the game: saves the last minute at once (a beep, then a higher one when it is saved). The last four to five minutes are saved when you quit.')
    env['KZ_WAITS'], env['KZ_WAITS_LAST'] = os.path.join(root, 'waits', 'play-%s.waits' % name), '900'
if a.route:
    os.makedirs(R.ROUTES, exist_ok=True)
    env['KZ_ROUTE_SAVE'] = os.path.join(R.ROUTES, a.route + '.raw')
    save = os.path.join(root, 'saves', 'route-' + a.route)            # the checkpoint it starts from: K2X_SAVE=route-NAME for the test script
    if os.path.isdir(save):
        shutil.rmtree(save)
    shutil.copytree(os.path.join(user, 'dev_hdd0'), os.path.join(save, 'dev_hdd0'))
    env.setdefault('KZ_TEST_STOCK', '256')
    env.setdefault('KZ_TEST_STOCK_DUMP', os.path.join(root, 'auto', name + '.part'))
    print('Your way, view and shots are kept as route "%s", from the first step on.' % a.route)
if a.ticks:
    os.makedirs(os.path.join(root, 'stacks'), exist_ok=True)
    env['KZ_TICK_STACKS'] = os.path.join(root, 'stacks', name + '-ticks.txt')
watch = C.Watch(os.path.basename((a.program or [exe])[0]))
r = subprocess.run(a.program or [exe, eboot, user], cwd=pack, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
watch.stop()
time.sleep(0.5)
for d in ('frames', 'logs'):
    os.makedirs(os.path.join(root, d), exist_ok=True)
log = r.stderr.decode('utf-8', 'replace')
with open(os.path.join(root, 'logs', name + '.log'), 'w', encoding='utf-8') as f:
    f.write(log)
t = np.array(flips, '<u8')
t.tofile(os.path.join(root, 'frames', name + '.flips'))
t = t.astype(np.int64)
watch.save(os.path.join(root, 'frames', name + '.cpu.csv'))
bad = [s for s in log.splitlines() if 'FATAL' in s]
print('ended with code %d%s; %d frames; %s' % (r.returncode, ', ' + bad[0][:200] if bad else '', len(t), name))
shown = [('as the game makes them, before any limiter or pace', t)]
if os.path.exists(pace):
    raw = open(pace, 'rb').read()
    rows = np.frombuffer(raw[:len(raw) // K.T.itemsize * K.T.itemsize], K.T)
    frames, blanks = (rows['kind'] == 1).sum(), rows[rows['kind'] == 2]['a'].astype(np.int64)
    if frames > 100 and .8 < len(blanks) / frames < 1.2:       # a variable refresh rate: a refresh for each frame
        shown.append(('at the monitor', blanks))
for what, t in shown:
    if len(t) <= 100:
        continue
    print('  %s\n  minute:second   average   1 %% low   0.1 %% low   longest ms   over 1 ms from the one before' % what)
    for s in range(0, int((t[-1] - t[0]) / 1e9) + 1, 15):
        d = np.diff(t[(t >= t[0] + s * 10**9) & (t < t[0] + (s + 15) * 10**9)]) / 1e6
        if len(d) > 100:
            print('  %6d:%02d %14.0f %9.0f %11.0f %12.1f %12.1f %%' % (s // 60, s % 60, 1000 / d.mean(), 1000 / np.percentile(d, 99), 1000 / np.percentile(d, 99.9), d.max(), 100 * (np.abs(np.diff(d)) > 1).mean()))
watch.report()
if a.route:
    print('  ' + R.trim(a.route))
for l in [l for l in log.splitlines() if 'waits: F8' in l]:
    print('  ' + l.split('] ', 1)[-1])
