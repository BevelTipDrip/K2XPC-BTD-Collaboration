"""FRAME RATE: CUSTOM (kb, custom-cap): the beat that gives way to a late frame, together with the wait before the camera reads the input (input_soon in gcm.cpp), against the grid of the fixed rates.
A model of the main thread, the vertical blank thread, the queue thread, the card and the presenting thread; not the game. Times in ms."""
import numpy as np
CU = .9                                          # from leave to leave the beat catches up by at most a tenth of a step
def run(how, cap, before, after, sd, queue, card, card_sd, spike=0, hand=1., slow=0, n=9000):
    """before, after: the main thread's work up to the camera and from there to its flip. how: grid | period (the wait goes by the mean time between leaves) | next (by the leave that is really next)"""
    rng = np.random.default_rng(2); P = 1000 / cap; B = [0., P]; grid = P; flip = taken = 0.; through = done = 0.; period = P; margin = .6; works = []; lates = frames = 0; ideal = handed = None; out = []; early = []; delay = []
    was, nxt = 0., P                                  # the last blank and the next
    for i in range(n):
        start = max(flip, through); c = start + max(.2, rng.normal(before, sd / 2))
        if len(works) >= 10:
            need = np.partition(works[-30:], int(len(works[-30:]) * .95))[int(len(works[-30:]) * .95)] + margin
            step = P if how == 'next' else period; b = nxt if how == 'next' else was + period
            while b < c: b += step
            if b - need > c + .2: c = b - need
        w = max(.2, rng.normal(after, sd)) + (slow if 300 < i < 500 else 0) + (spike if rng.random() < .01 else 0); works.append(w); flip = c + w
        while True:                                   # blanks until one leaves this frame go: a leave is in hand from `nxt` on
            if nxt >= flip or how != 'grid' or nxt + P > flip: break
            nxt += P
        t = max(flip, nxt, through); late = flip > nxt; lates += late; frames += 1
        if frames == 60: margin = min(margin + .3, 3.) if lates > 3 else max(margin - .05, .4) if not lates else margin; lates = frames = 0
        if 3 < nxt - was < 60: period = period * .9 + (nxt - was) * .1
        was = nxt
        if how == 'grid':
            nxt += P
            while nxt < t - P: nxt += P
        else:
            if was - grid > P: grid = was
            grid += P; nxt = max(grid, was + CU * P, t + CU * P if t > was + .3 else 0)
        through = t + queue; g = max(through, done) + max(.5, rng.normal(card, card_sd)); done = g
        if ideal is None: due = g + 1
        else:
            due = ideal + P
            if how == 'grid':
                if .6 * P < g - due < 3.6 * P: due += np.ceil((g - due) / P - .06) * P
            elif g - due > P: due = g
        call = max(due, g, handed + .99 * P if how != 'grid' and handed is not None else 0); handed = call; out.append(call); early.append(due - g); delay.append(call - c)
        k = min(len(early), 125); v = np.partition(early[-k:], k // 25)[k // 25] if k >= 25 else hand
        ideal = due + np.clip((hand - v) * .02, -.03, .06)
    d = np.diff(out[1500:]); return '%6.2f a second, 1 %% low %6.1f, 0.1 %% low %6.1f, longest %4.1f, off by over 1 ms %4.1f %%, input to hand-over %4.1f' % (1000 / d.mean(), 1000 / np.percentile(d, 99), 1000 / np.percentile(d, 99.9), d.max(), 100 * (np.abs(d - P) > 1).mean(), np.median(delay[1500:]))
if __name__ == '__main__':
    for what, a in (('60 on a Deck: 2 + 6 ms, queue 5, card 6', (60, 2, 6, 1., 5, 6, .8, 0, 5)), ('60 on a Deck, more uneven', (60, 2, 7, 1.8, 5, 6, 1.2, 0, 5)), ('60 on a Deck, after 200 slow frames (+14 ms)', (60, 2, 6, 1., 5, 6, .8, 0, 5, 14)), ('the same, the queue 9 ms', (60, 2, 6, 1., 9, 4, .8, 0, 5, 14)), ('the same, before the camera 5, after it 8', (60, 5, 8, 1., 5, 6, .8, 0, 5, 14)), ('60 on the PC', (60, .3, 1.5, .3, 1, 3.5, .3)), ('60 on the PC, 12 ms more in one of a hundred', (60, .3, 1.5, .3, 1, 3.5, .3, 12)), ('237 on the PC, held', (237, .3, 1.5, .2, .8, 2.6, .2)), ('237, the card a little too slow (4.6)', (237, .3, 1.5, .2, .8, 4.6, .3)), ('237, the processor too slow', (237, .5, 3.6, .4, 1.2, 2.6, .3))):
        print(what)
        for h in ('grid', 'period', 'next'): print('   %-7s' % h, run(h, *a))
