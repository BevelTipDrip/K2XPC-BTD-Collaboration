"""Starts a package of the series for upstream for playing, with the saves and settings of the player package; frame times and log stay in memory until the game ends.

    py -3.14 kb/tools/k2xplay.py [--package v110-9-address-check] [--set KZ_A=1,KZ_B=2] [--name NAME]
    py -3.14 kb/tools/k2xplay.py --plain          upstream's 1.1.0 as it is, to compare with (its package differs only in the stamp of the game code)

The packages are in <workspace>/K2XPC-upstream/build/package. Without --set: KZ_FRAMES_AHEAD=2, the one switch of the series that is off by itself. Ends with the lows of every 15 s.
Before the first time on a day it copies the saves and settings to <captures>/userdata-<date>.
Files: <captures>/frames/NAME-<date-time>.flips (every flip's time, ns), <captures>/logs/NAME-<date-time>.log. For the user: it starts the game.
Written 2026-12-24 (upstream-contributions). Needs numpy.
"""
import argparse
import os
import shutil
import subprocess
import sys
import time

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import k2xauto as A  # noqa: E402

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument('--package', default='v110-9-address-check')
ap.add_argument('--set', default='KZ_FRAMES_AHEAD=2')
ap.add_argument('--name', default='series')
ap.add_argument('--plain', action='store_true')
ap.add_argument('--program', nargs='+', help='another program in place of the game, to test this script')
a = ap.parse_args()
if a.plain:
    a.package, a.set, a.name = 'v110-game-stamp', '', 'plain'
if A.running():
    sys.exit('K2XPC is already running: close it first')
root = os.path.dirname(A.OUT)
up = os.path.join(A.WORK, 'K2XPC-upstream', 'build')
pack = os.path.join(up, 'package', a.package)
exe = os.path.join(pack, 'K2XPC.exe')
eboot = os.path.join(A.DISC, 'BCUS98116', 'USRDIR', 'EBOOT.elf')
for f in (exe, eboot, os.path.join(pack, 'game', 'k2xpc_game.dll')):
    if not os.path.isfile(f):
        sys.exit('not there: ' + f)
cache = os.path.join(up, 'play-gpu')
os.makedirs(cache, exist_ok=True)
env = dict(os.environ, KZ_DISC=A.DISC, KZ_PROGRAMS=os.path.join(pack, 'game', 'shaders', 'programs.bin'), KZ_GPU_CACHE=cache, KZ_FOCUS='1', KZ_LOG_TIME='1', KZ_FRAMES=A.PIPE)
for kv in filter(None, a.set.split(',')):
    k, v = kv.split('=', 1)
    env[k.strip()] = v.strip()
name = '%s-%s' % (a.name, time.strftime('%Y%m%d-%H%M%S'))
user, keep = os.path.join(A.PACKAGE, 'userdata'), os.path.join(root, 'userdata-' + time.strftime('%Y%m%d'))
if not a.program and not os.path.isdir(keep):   # the package may be of a newer K2XPC than the one the saves come from
    shutil.copytree(user, keep, ignore=shutil.ignore_patterns('gpu', 'dev_hdd1', '*.log', '*.txt.gz'))
    print('Saves and settings copied to ' + keep)
flips = []
A.listen(flips)
time.sleep(0.2)
print('Playing %s (%s, %s). Quit the game as usual; the numbers come then.' % ('upstream 1.1.0 without our changes' if a.plain else 'the series for upstream', a.package, a.set or 'no switches'), flush=True)
r = subprocess.run(a.program or [exe, eboot, user], cwd=pack, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
time.sleep(0.5)
for d in ('frames', 'logs'):
    os.makedirs(os.path.join(root, d), exist_ok=True)
log = r.stderr.decode('utf-8', 'replace')
with open(os.path.join(root, 'logs', name + '.log'), 'w', encoding='utf-8') as f:
    f.write(log)
t = np.array(flips, '<u8')
t.tofile(os.path.join(root, 'frames', name + '.flips'))
t = t.astype(np.int64)
bad = [s for s in log.splitlines() if 'FATAL' in s]
print('ended with code %d%s; %d frames; %s' % (r.returncode, ', ' + bad[0][:200] if bad else '', len(t), name))
if len(t) > 100:
    print('  minute:second   average   1 %% low   0.1 %% low   longest ms' % ())
    for s in range(0, int((t[-1] - t[0]) / 1e9) + 1, 15):
        d = np.diff(t[(t >= t[0] + s * 10**9) & (t < t[0] + (s + 15) * 10**9)]) / 1e6
        if len(d) > 100:
            print('  %6d:%02d %14.0f %9.0f %11.0f %12.1f' % (s // 60, s % 60, 1000 / d.mean(), 1000 / np.percentile(d, 99), 1000 / np.percentile(d, 99.9), d.max()))
