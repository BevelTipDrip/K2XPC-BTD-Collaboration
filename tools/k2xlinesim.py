"""The wait before the camera reads the input (input_soon) and the frames that wait for their beat, at a fixed rate (kb, queue-drain). old: the next beat is taken for the new frame's own; new: each frame that still waits has a beat of its own first,
and FRAMES AHEAD 2 keeps one in hand. A model with the times of run qi-60 (2026-12-30), hitches among them; not the game."""
import numpy as np
def run(P, rule, ahead=1, need=1.27, work=.5, sd=.05, quick=(.5, 3.2), hitch=0., spike=0., n=20000):
    rng = np.random.default_rng(3); blank = 0.; asked = 0; let = 0; credit = False; flip = -.77; lets = []; stood = 0; longer = False; cams = []; flips = []
    hold = max(ahead, 1) - 1; T = 0.                                  # T: the last beat that has passed; frames asked for: `asked`, let go: `let`
    def beats(t):                                                     # let the beats up to t pass
        nonlocal T, let, credit
        while T + P <= t:
            T += P
            if asked > let: let += 1; lets.append(T)
            else: credit = True
    def ask(t):
        nonlocal asked, let, credit
        beats(t); asked += 1
        if credit: credit = False; let += 1; lets.append(t)            # a leave in hand: it goes at once
    ask(flip)
    for i in range(n):
        c = flip + rng.uniform(*quick) + (hitch if rng.random() < .002 else 0)
        need_go = asked - 1 - hold if hold else asked - 1               # the game's own brake: it goes on when the frame before the last is through the queue
        while len(lets) < max(need_go, 0): beats(T + P)
        if need_go > 0: c = max(c, lets[need_go - 1] + rng.uniform(2, 4.5))
        beats(c); b = T + P; waiting = asked - let
        if rule == 'new': b += (waiting - hold) * P
        elif longer: b += P; longer = False
        cam = b - need if b - need > c + .2 else c
        beats(cam); stood = stood + 1 if asked - let > 0 else 0      # counted at the end of the wait, as KZ_QUEUE_DRAIN does
        if rule == 'old' and hold == 0 and stood >= 60: longer = True; stood = 0
        flip = cam + max(.1, work + rng.normal(0, sd)) + (spike if rng.random() < .01 else 0); ask(flip); cams.append(cam); flips.append(flip)
    while len(lets) < asked: beats(T + P)
    shown = np.array(lets[1:n + 1]); delay = shown - np.array(cams); line = shown - np.array(flips) > P * .95
    d = np.diff(shown[50:]); return 'a frame in the line %5.1f %% of the time | camera to its beat, middle %5.1f ms | leaves over 1.4 steps apart %5.2f %%' % (100 * np.mean(line), np.median(delay), 100 * (d > 1.4 * P).mean())
if __name__ == '__main__':
    for P, name in ((16.667, '60'), (8.333, '120')):
        for what, kw in (('calm', {}), ('hitches of 40 ms', {'hitch': 40.}), ('work 6 ms longer in 1 of 100', {'spike': 6.})):
            for rule, a in (('old', 1), ('new', 1), ('old', 2), ('new', 2)): print('%-4s %-29s %s, %d ahead: %s' % (name, what, rule, a, run(P, rule, a, **kw)))
