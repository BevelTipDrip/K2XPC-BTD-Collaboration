# prof.py SAMPLES.txt [TOP]: names what the sampler (runtime/src/sampler.cpp, KZ_SAMPLE) saw. Per thread: how much of the time it ran
# and where; then the functions that took most of all running time. Samples in Windows' own modules (waits, sleeps) count as waiting.
import sys, os, subprocess, collections, bisect, json
path = sys.argv[1]; top = int(sys.argv[2]) if len(sys.argv) > 2 else 40
mods, names, samples = [], {}, []
for l in open(path, errors='replace'):
    p = l.split(None, 3)
    if p[0] == 'module': mods.append((int(p[1], 16), int(p[2], 16), p[3].strip()))
    elif p[0] == 'thread': names[int(p[1])] = p[2] if len(p) > 2 else '?'
    else: samples.append((int(p[0]), int(p[1], 16)))
mods.sort(); starts = [m[0] for m in mods]
def module(rip):
    i = bisect.bisect_right(starts, rip) - 1
    if i >= 0 and rip < mods[i][0] + mods[i][1]: return mods[i]
    return None
ours = lambda m: m and os.path.basename(m[2]).lower() in ('kz2.exe', 'k2xpc.exe', 'k2xpc_game.dll')
want = collections.defaultdict(set)
for tid, rip in samples:
    m = module(rip)
    if ours(m): want[m[2]].add(rip - m[0])
sym = {}
for mpath, rvas in want.items():
    rvas = sorted(rvas); inp = ''.join('0x%x\n' % r for r in rvas)
    out = subprocess.run(['llvm-symbolizer', '--obj=' + mpath, '--relative-address', '--no-inlines', '-C', '--output-style=JSON'], input=inp, capture_output=True, text=True).stdout
    for r, line in zip(rvas, out.strip().split('\n')):
        try:
            j = json.loads(line)['Symbol'][0]; f = j['FunctionName'] or '?'
            if not j.get('FileName') and not os.path.basename(mpath).lower().startswith('k2xpc_game'): f = '(no line) near %s +%x' % (f[:60], r & ~0xfff) # a name without a source line is only the nearest symbol: often wrong
        except Exception: f = '?'
        sym[(mpath, r)] = f[:110]
def where(rip):
    m = module(rip)
    if not m: return '?'
    b = os.path.basename(m[2])
    return sym.get((m[2], rip - m[0]), b) if ours(m) else '[' + b + ']'
waiting = lambda w: w.startswith('[') and w.lower() in ('[ntdll.dll]', '[kernelbase.dll]', '[kernel32.dll]', '[win32u.dll]')
per = collections.defaultdict(collections.Counter)
for tid, rip in samples: per[tid][where(rip)] += 1
ticks = max(sum(c.values()) for c in per.values())
print('%d samples, %d threads; per thread: share of the time it ran (not in a Windows wait), and its top functions' % (len(samples), len(per)))
rows = []
for tid, c in per.items():
    n = sum(c.values()); run = sum(v for w, v in c.items() if not waiting(w)); rows.append((run / ticks, tid, c, n))
for share, tid, c, n in sorted(rows, reverse=True)[:24]:
    if share < 0.02: break
    best = [(w, v) for w, v in c.most_common() if not waiting(w)][:3]
    print('  %5.1f%%  %-28s %s' % (100 * share, '%d %s' % (tid, names.get(tid, '?'))[:28], ' | '.join('%s %.0f%%' % (w[:48], 100 * v / n) for w, v in best)))
allc = collections.Counter()
for c in per.values():
    for w, v in c.items():
        if not waiting(w): allc[w] += v
tot = sum(allc.values())
print('\nall running time by function (%d samples):' % tot)
for w, v in allc.most_common(top): print('  %5.1f%%  %s' % (100 * v / tot, w))
if len(sys.argv) > 3: # prof.py SAMPLES TOP THREAD: that thread's own functions
    for tid, c in per.items():
        if sys.argv[3] not in names.get(tid, '?'): continue
        n = sum(c.values()); print('\n%s (%d samples):' % (names.get(tid, '?'), n))
        for w, v in c.most_common(int(sys.argv[2])): print('  %5.1f%%  %s' % (100 * v / n, w))
