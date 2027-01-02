"""minds.py RUN: what the minds of the AI soldiers take in each tick of the logic, one by one (test/minds, KZ_MINDS=file; <captures>/deck/RUN.minds, on the way itself by RUN.json).
How many there are, each part, the longest single one, and how even it could be: cut between soldiers into N pieces, each a part of the tick's own time.  From kb/. Made 2027-01-01."""
import json, sys
import numpy as np
n = sys.argv[1]; D = np.loadtxt('../captures/deck/%s.minds' % n, dtype=np.uint64, converters={1: lambda s: int(s, 16)}, encoding='latin1'); z = json.load(open('../captures/deck/%s.json' % n))['stretches'][0]
what, who, at, clock, own = (D[:, i] for i in range(5)); at = at.astype('i8'); clock = clock.astype('f8') / 1e6; own = own.astype('f8') / 1e6; use = own if own.any() else clock
way = (at > z['from']) & (at < z['to']); W = lambda k: np.flatnonzero(way & (what == k)); q = lambda x: 'middle %.2f, 95 %% %.2f, longest %.2f' % (np.median(x), np.percentile(x, 95), x.max())
NAMES = {0: 'see (+64)', 1: 'plan (+68)', 2: 'act (+72)', 3: 'move (+76)', 4: 'the loop B8A658', 5: 'AIManager 5877B0', 6: 'the other list B8A938', 7: 'the queue after it 62A7A0', 8: 'the whole second part 326920'}
L = W(4); print('%s: %d ticks; soldiers in the list: middle %d, most %d; %s' % (n, len(L), np.median(who[L]), who[L].max(), 'processor time' if own.any() else 'by the clock'))
for k in (8, 5, 4, 6, 7): x = W(k); len(x) and print('  %-30s ms a tick: mean %.2f, %s' % (NAMES[k], use[x].mean(), q(use[x])))
for k in (0, 1, 2, 3): x = W(k); print('  %-12s %5.1f a tick, one takes ms: mean %.3f, %s; all of a tick %.2f' % (NAMES[k], len(x) / len(L), use[x].mean(), q(use[x]), use[x].sum() / len(L)))
# one soldier = all his calls in a row within one loop; "see" and "plan" of the marked ones: see comes first for all of them, plan follows in his turn
single, ticks = [], []
S = W(0).tolist() + W(1).tolist() + W(2).tolist() + W(3).tolist(); S = np.array(sorted(S, key=lambda i: at[i])); sa = at[S]
for i in L:
    a, b = np.searchsorted(sa, (at[i], at[i] + clock[i] * 1e6)); c = S[a:b]; see = [use[j] for j in c if what[j] == 0]; rest = {}
    for j in c:
        if what[j]: rest[who[j]] = rest.get(who[j], 0) + use[j]
    order = list(rest.values()); single += order; ticks.append(see + order)
single = np.array(single); print('  one soldier in his turn (plan, act, move) ms: mean %.3f, %s; over 0.5 ms: %.1f %% of them' % (single.mean(), q(single), 100 * (single > .5).mean()))
for N in (1, 2, 3, 4, 5):
    worst = []
    for t in ticks: # pieces of whole steps, each until its share of what is left is reached
        left, k, m = sum(t), N, 0.; i = 0
        while i < len(t):
            share, x = left / k, 0.
            while i < len(t) and (x == 0 or x + t[i] / 2 <= share or k == 1): x += t[i]; i += 1
            left -= x; k = max(k - 1, 1); m = max(m, x)
        worst.append(m)
    worst = np.array(worst); print('  in %d piece%s: the longest piece of a tick ms: %s' % (N, '' if N == 1 else 's', q(worst)))
