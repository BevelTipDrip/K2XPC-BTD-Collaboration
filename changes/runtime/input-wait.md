---
id: input-wait
title: "INPUT WAIT: how much time the game keeps for a frame after it has waited to read the input"
digest: "4 ms to spare: as few missed refreshes as 2 ahead for 4 ms of delay, not 17 (one run each). OFF is worst: a picture 58 ms old at 60, with AUTO 29."
chapter: port
plain: "At a frame rate cap the game waits as long as it can before it reads the mouse, so that the picture shows a younger movement. That leaves almost no time for anything unforeseen. The player can now choose how much is kept, or have no wait at all."
gain: "PC at 60 and 120: no late picture with any of the four settings; Steam Deck, 87 s: 8 missed refreshes with 4 ms to spare, 18 as it was (one run each, to be confirmed)"
area: runtime
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/gcm.cpp
  - runtime/src/port_settings.cpp
  - runtime/src/port_settings.h
symbols:
  - input_spare
  - jit_on
settings: []
tests:
  - tests/settings/run.sh
docs:
  - data/frame-pipeline-2026-12-30.txt
  - data/input-wait-2026-12-30.txt
issues:
  - "[[input-latency]]"
depends_on: []
related:
  - "[[frames-ahead]]"
  - "[[queue-drain]]"
checked: 2026-12-30
---
## What it does

`input_wait` in port_settings.txt, INPUT WAIT in the menu below FRAMES AHEAD: AUTO (0) as upstream made it; 2 to 10: the wait ends that many milliseconds sooner than the frame needs at least, and where there is less time than that the game does not wait; OFF (-1): it never waits.

## Invariants

- Only at a FRAME RATE of the game's own with INPUT DELAY REDUCED. At UNCAPPED and VRR upstream's wait never ran.
- INPUT DELAY ORIGINAL is something else: the view goes by the console's 15 ticks a second again (upstream's docs/INPUT.md: the stick 19 to 70 ms, the mouse 4.5 to 34).

## Interactions

- [[frames-ahead]] 2 gives a frame a whole period more: 46 ms old at 60 when a picture shows, against 29 with 1 and 33 with 1 and 4 ms to spare.
- OFF: the game runs ahead until FRAMES AHEAD stops it, and one more frame stands in the queue: 58 ms at 60, 29 at 120. [[queue-drain]] counts inside the wait, so it does nothing then.

## Evidence

- [Data](../../docs/data/input-wait-2026-12-30.txt). PC (4K, MSAA 4x, G-Sync): at 60 and 120 no frame over 1 ms off with any of the four; at CUSTOM 237 while turning all miss some. Steam Deck at AUTO, missed refreshes in 87 s: AUTO 18, OFF 25, 4 ms to spare 8, 2 ahead 7. One run each.
- **The user's own play on the Deck, everything at AUTO: 7 missed refreshes in 227 s, a tank battle among them**; with the wait OFF or at 10 ms and 0 or 2 ahead 33 to 58 a minute (other places of the level). AUTO stays the default.
- Not measured: the delay on the Deck; 2, 6, 8 and 10 ms.

## History and pitfalls

- 2026-12-21: upstream's 1.0.4 brings the wait (his issue 40), on by default. His note: at 120 "frames come a little less evenly (99% 8.8 -> 9.2 ms)". The user, 2026-12-30: "the authors "frames came a little less evenly" is off the mark, because as we found, they've been measuring incorrectly." What was found on the 29th: his tool looks at the hand-over, and what the screen showed was much less even than that (at 120 within 5 %: handed over 66 to 76 %, on the screen 51 %; [data](../../docs/data/input-latency-2026-12-29.txt)). So his figure is no measure of what one sees.
- 2026-12-30: the user: "I think the scheme being used to wait for Inputs ia less than ideal", and "Add a setting for the input delay to the menu so I can test it myself".
