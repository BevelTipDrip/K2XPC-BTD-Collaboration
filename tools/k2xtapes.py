"""SPU jobs on tape (branch feature/job-tapes, runtime/src/job_tapes.h): record them once in the game, then run them again without it, the translated program against one written anew.

    py -3.14 kb/tools/k2xtapes.py play [PROGRAM] [--set KZ_A=1,KZ_B=1] [--near 0.00001]     no game: some seconds. PROGRAM: wws23. With --set (what is native) the original is played first, then with it
    py -3.14 kb/tools/k2xtapes.py record NAME [--save heavy-level2] [--views smoky,fire]    starts the game: only when nobody is at the PC (k2xauto.py)

Tapes: <captures>/tapes/NAME.tapes. **They hold data of the game: never into git, the kb or an upload.** How to write a program anew: docs/spu-rewrite.md. Written 2026-12-28."""
import argparse
import os
import shutil
import subprocess
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CODE, TAPES = os.environ.get('K2X_CODE') or os.path.join(W, 'K2XPC-BTD-Collaboration'), os.path.join(W, 'captures', 'tapes')      # K2X_CODE: another checkout, with a build of its own in build/svc
PACKAGE = os.environ.get('K2X_TAPES_EXE') or os.path.join(W, 'K2XPC-upstream', 'build', 'package', 'test-tapes')
ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
sub = ap.add_subparsers(dest='what', required=True)
p = sub.add_parser('play')
p.add_argument('program', nargs='?')
p.add_argument('--tape', default='level2')
p.add_argument('--set', default='')
p.add_argument('--near', default='')
p.add_argument('--rounds', default='12')
r = sub.add_parser('record')
r.add_argument('name')
r.add_argument('--save', default='heavy-level2')
r.add_argument('--views', default='smoky,fire')
r.add_argument('--seconds', default='25')
r.add_argument('--only', default='', help='EVERY,MOST,PROGRAM: 11,1200,wws02 for many jobs of one program')
a = ap.parse_args()
if a.what == 'record':
    os.makedirs(TAPES, exist_ok=True)
    env = dict(os.environ, K2X_SAVE=a.save, K2X_EXE=PACKAGE)
    sys.exit(subprocess.run([sys.executable, os.path.join(W, 'kb', 'tools', 'k2xauto.py'), 'run', 'tapes-' + a.name, '--set', 'KZ_NATIVE=0,KZ_JOB_TAPES=' + os.path.join(TAPES, a.name + '.tapes').replace('\\', '/') + (';' + a.only.replace(',', ';') if a.only else ''),
                             '--seconds', a.seconds, '--views', a.views], env=env).returncode)
exe, to = os.path.join(CODE, 'build', 'svc', 'kz2.exe'), os.path.join(CODE, 'build', 'svc', 'tapes', 'K2XPC.exe')      # the game code asks for a program of this name
os.makedirs(os.path.dirname(to), exist_ok=True)
if not os.path.exists(to) or os.path.getmtime(to) < os.path.getmtime(exe):
    shutil.copy2(exe, to)
base = {k: v for k, v in os.environ.items() if not k.startswith('KZ_')}
base.update(KZ_NATIVE='0', KZ_GAME_MODULE=os.path.join(PACKAGE, 'game', 'k2xpc_game.dll'), KZ_ROUNDS=a.rounds)
for title, more in [('as translated', {})] + ([('with ' + a.set, dict(x.split('=', 1) for x in a.set.split(',') if x))] if a.set else []):
    env = dict(base, **more)
    if more or a.near:
        env['KZ_TAPE_NEAR'] = a.near or '0'
    o = subprocess.run([to, '--play-tapes', os.path.join(TAPES, a.tape + '.tapes')] + ([a.program] if a.program else []), env=env, capture_output=True, text=True, encoding='utf-8', errors='replace')
    print(title)
    print('\n'.join('  ' + x[:260] for x in (o.stdout + o.stderr).split('\n') if x.strip() and 'native code:' not in x))
