"""Where one program's or the main thread's time goes: the game's own work, what the translation adds, K2XPC's runtime, Windows. From KZ_SPU_STACKS or KZ_MAIN_STACKS samples of a build with line tables (KZ_SPU_LINES, KZ_PPU_LINES).

    py -3.14 kb/tools/k2xwhere.py FILE [--top N] [--spu ELF]        needs llvm-symbolizer in the PATH

Each sample's first address goes to an owner: with inline frames, the inlined helper of spu_ops.h / ppu_ops.h names the kind of work (a load with its byte order, a shuffle, a float with its range check, ..), the outermost one the translated
function. Samples of a worker that only sleeps after the program (WaitOnAddress under the worker's loop) are left out and counted apart. Written 2026-12-25 (gpu-starved).
"""
import argparse
import collections
import json
import os
import re
import subprocess

p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
p.add_argument('file')
p.add_argument('--top', type=int, default=22)
a = p.parse_args()
L = open(a.file, errors='replace').read().split('\n')
mods, S = [], []
for l in L:
    if l.startswith('module'):
        q = re.match(r'module\S*\s+([0-9A-Fa-f]+)\s+([0-9A-Fa-f]+)\s+(.*)', l)
        if q:
            mods.append((int(q[1], 16), int(q[2], 16), q[3]))
            continue
        q = l.split()                                          # the main thread's file: the modules on one line, address and size only
        mods += [(int(x, 16), int(y, 16), z) for x, y, z in zip(q[1::2], q[2::2], ('k2xpc_game.dll', 'kz2.exe', 'ntdll.dll'))]
    elif re.match(r'^[0-9A-Fa-f]{6,}( |$)', l):
        S.append([int(x, 16) for x in l.split()])


def mod(x):
    for i, (b, n, _) in enumerate(mods):
        if b <= x < b + n:
            return i
    return -1


want = collections.defaultdict(set)
for s in S:
    for i, x in enumerate(s[:6]):
        m = mod(x)
        if m >= 0 and mods[m][2].lower().endswith(('k2xpc_game.dll', 'kz2.exe')):
            want[m].add(x - mods[m][0] - (1 if i else 0))
sym = {}
for m, r in want.items():
    r = sorted(r)
    o = subprocess.run(['llvm-symbolizer', '--obj=' + mods[m][2], '--relative-address', '-C', '--output-style=JSON'], input=''.join('0x%x\n' % x for x in r), capture_output=True, text=True).stdout.strip().split('\n')
    for x, l in zip(r, o):
        try:
            sym[m, x] = [(f['FunctionName'].split('(')[0], os.path.basename(f.get('FileName', '').replace('\\', '/')), f.get('Line', 0)) for f in json.loads(l)['Symbol']]
        except Exception:
            sym[m, x] = [('?', '', 0)]


def frames(x, i):
    m = mod(x)
    if m < 0:
        return [('other', '', 0)]
    k = (m, x - mods[m][0] - (1 if i else 0))
    return sym.get(k, [(os.path.basename(mods[m][2]), '', 0)])


asleep, own, fun, helper, via = 0, collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter()
for s in S:
    f = frames(s[0], 0)
    outer = f[-1][0]
    chain = [frames(x, i)[-1][0] for i, x in enumerate(s[1:6], 1)]
    game = next((c for c in [outer] + chain if 'gen_' in c or re.match(r'(sub|orig)_[0-9A-F]{8}', c)), None)
    if 'ntdll' in outer and game is None:
        asleep += 1
        continue
    if 'gen_' in outer or re.match(r'(sub|orig)_[0-9A-F]{8}', outer):
        fun[outer] += 1
        inner = f[0][0] if len(f) > 1 else 'plain'
        helper[inner.replace('kz::', '')] += 1
        own['translated game code'] += 1
    elif 'ntdll' in outer or outer == 'other' or outer.lower().endswith('.dll'):
        own['Windows, called by ' + (next((c for c in chain if not c.lower().endswith('.dll') and c not in ('other', '?') and 'gen_' not in c), '?')).replace('kz::', '')] += 1
    else:
        own['K2XPC runtime'] += 1
        via[outer.replace('kz::', '')] += 1
n = len(S) - asleep
print('%s: %d samples, %d asleep left out' % (a.file, len(S), asleep))
for t, c in (('owner', own), ('translated function', fun), ('inside translated code, by helper', helper), ('runtime function', via)):
    print('-- ' + t)
    for k, v in c.most_common(a.top if t != 'owner' else 9):
        print('  %5.1f %%  %s' % (100 * v / n, k[:110]))
