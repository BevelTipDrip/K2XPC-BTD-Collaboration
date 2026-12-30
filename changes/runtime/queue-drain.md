---
id: queue-drain
title: "KZ_QUEUE_DRAIN: no frame stands in the line for the rest of the session"
digest: "The wait counts frames not let go yet (leaves), where commands are read. A blank's time and leave change under one lock: the camera comes within 1 ms of it."
chapter: port
plain: "At a fixed frame rate one finished frame stayed in the line for good, and every picture came a whole frame late. Now each frame waits for the beat that is really its own."
gain: "from the hand to the screen, PC: 51 → 35 ms at 60, 28 → 20 at 120; CUSTOM 237 about 18 → 13"
area: runtime
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/gcm.cpp
symbols:
  - input_soon
settings:
  - KZ_QUEUE_DRAIN
tests: []
docs:
  - data/line-at-fixed-rates-2026-12-30.txt
  - data/fixed-refresh-60-2026-12-30.txt
issues:
  - "[[input-latency]]"
depends_on: []
related:
  - "[[frames-ahead]]"
  - "[[present-thread]]"
checked: 2026-12-29
---
## What it does

Each blank lets one frame go, and the game makes one a blank. A frame that once came to stand in the line (a hitch of some 100 ms while the level loads, seen in four runs of four) stands there for ever: whether it does is luck. When one has stood there before each of the last 60 frames, `input_soon` waits one blank longer, once. One picture is
shown twice for it.

## Invariants

- Waiting frames = flips the game asked for less flips the queue has reached, counted at the end of the wait. With [[frames-ahead]] n, n - 1 of them are meant to be there.
- Only where the input wait is on: at a fixed FRAME RATE with INPUT DELAY REDUCED. At UNCAPPED nothing of it runs.

## Interactions

- The upstream input wait (INPUT DELAY REDUCED) aims at the next blank: with a frame in the line its input was read a frame too early, in upstream's builds, too (1.1.6 at 60).

## Evidence

- PC, second level, flicks, 20 s, one run each, from the input to the screen, middle / worst 1 % ([data](../../docs/data/input-latency-2026-12-29.txt)): 60 fps 50.3 / 58.5 to 33.6 / 41.8 ms; 120 fps 27.6 / 32.1 to 18.9 / 27.6. As even as before (no frame over 1.5 periods; off by over 1 ms: 0.0 and 0.2 %). The line was cleared once in each run.
- The Steam Deck: not tried yet.

## History and pitfalls

- **2026-12-30: does not work at the fixed 60 in the release branch** (e96a0ee, PC): it lets a frame out twenty times in twenty seconds and one stands there again each time; 19 to 21 ms from the game's flip to the queue's, 48.6 to 54.1 from the input to the screen, where 33.6 was measured on the 29th. At CUSTOM 60 it does work (3 ms). **Cause found** the same day ([data](../../docs/data/line-at-fixed-rates-2026-12-30.txt)): with an empty line the game is sometimes at its camera before the beat that lets the frame before go; `input_soon` takes that beat for the new frame's own, does not wait, and two frames are made for one beat. FRAMES AHEAD 0 does not help. **Built anew after the talk** (6cf601e, 1704950, 4f767e8; the user: "Yes, the trade off seems worth it"): no line any more at 60, 120, CUSTOM 60 and 237, one frame in hand at FRAMES AHEAD 2, 0 pairs. The two steps before the last were wrong in ways that 60 alone did not show: test every rate.

- 2026-12-29: the first try counted at the beginning of the wait and stuttered once a second (ld-60: 0.1 % low 29).
