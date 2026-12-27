---
id: giant-ticks
kind: issue
title: "In a fight, single logic ticks compute for 10 to 17 ms and make one frame of 15 to 20 ms each"
state: open
opened: 2026-12-27
updated: 2026-12-27
cards:
  - "[[tick-spread]]"
  - "[[newest-count]]"
issues:
  - "[[occlusion-query-latency]]"
---
# Giant logic ticks

## Now (2026-12-27)

- **Found** in three sessions of the user (second level, machine gun against a building with soldiers): about once a minute a logic tick (`sub_253FB8`, on the main thread) takes 10.5 to 17.3 ms
  instead of 2.2 (99 %: 4.8), without waiting for anything. The frame it falls into takes 15 to 16 ms. The first tick after loading is as long, which nobody sees.
- Around these the ordinary ticks are longer too (3.0 ms in the middle, 5 to 6.7 at worst), and each makes a frame of 5.5 to 8 ms, 15 times a second: a wave in the frame-time graph.
- **Not known: which part of the logic.** No scripted run has such a tick. The recording says only where the tick begins and ends.
- KZ_TICK_SPREAD does not help: it spreads the parts after the tick (second part, physics steps), not the tick itself.

## Next

1. A session of the user with `k2xplay.py --ticks` (test version, branch `test/capture`, `KZ_TICK_STACKS`): samples of every tick over 5 ms. Read with `k2xticks.py`.
2. By what it is: make it cheaper (native code, no repeated work), or give a part of it to another frame or worker.

## Evidence

`docs/data/machine-gun-2026-12-27.txt`, the last part.

## Timeline

- 2026-12-27: found in the recording of the user's session at 05:08, after [[newest-count]] had taken the wait for pixel counts away.
