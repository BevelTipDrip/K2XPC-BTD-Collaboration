"""FRAME RATE: CUSTOM (kb, custom-cap) against the grid of the fixed rates and against the first version, whose beat a late frame moved for good. A model of the vertical blank thread, the queue's leave and the presenting thread; not the game."""
import numpy as np
def run(how, cap, work, noise, spike, margin=1., cpu=.6, n=20000):
    rng = np.random.default_rng(1); P = 1000 / cap; nxt = grid = 0.; ideal = handed = None; free = 0.; out = []; early = []
    for i in range(n):
        w = max(.5, rng.normal(work, noise)) + (spike if rng.random() < .01 else 0)
        ready = max(free, nxt - 1.75 * cpu + rng.normal(0, cpu))      # the input is read as late as it can be: some four frames of a hundred are not ready at their leave
        t = max(ready, nxt); late = t > nxt + .3
        if how == 'grid':
            nxt += P
            while nxt < t - P: nxt += P
        elif how == 'moves': nxt = (t if late else nxt) + P
        else:
            if nxt - grid > P: grid = nxt
            grid += P; nxt = max(grid, nxt + .99 * P, t + .99 * P if late else 0)
        done = max(t, free) + w; free = done
        if ideal is None: due = done + 1
        else:
            due = ideal + P
            if how == 'grid':
                if .6 * P < done - due < 3.6 * P: due += np.ceil((done - due) / P - .06) * P
            elif how == 'moves': due = max(due, done)
            elif done - due > P: due = done
        call = max(due, done, handed + .99 * P if how == 'back' and handed is not None else 0); handed = call; out.append(call); early.append(due - done)
        k = min(len(early), 125); v = np.partition(early[-k:], k // 25)[k // 25] if k >= 25 else margin
        ideal = due + np.clip((margin - v) * .02, -.03, .06)
    d = np.diff(out[300:]); return '%6.2f a second, 1 %% low %6.1f, 0.1 %% low %6.1f, longest %4.1f, shortest %5.2f, off by over 1 ms %4.1f %%' % (1000 / d.mean(), 1000 / np.percentile(d, 99), 1000 / np.percentile(d, 99.9), d.max(), d.min(), 100 * (np.abs(d - P) > 1).mean())
if __name__ == '__main__':
    for what, a in (('60, held easily (PC)', (60, 8, .6, 0)), ('60, a Deck: 12 ms of work, uneven, 5 ms in hand', (60, 12, 1.2, 0, 5, 1.5)), ('60, 12 ms more in one frame of a hundred', (60, 8, .6, 12)), ('237, just held', (237, 3.2, .2, 0, 1, .3)), ('237, a little too heavy (4.6 ms)', (237, 4.6, .3, 0, 1, .3)), ('237, much too heavy (6 ms)', (237, 6, .4, 0, 1, .3))):
        print(what)
        for h in ('grid', 'moves', 'back'): print('   %-6s' % h, run(h, *a))
