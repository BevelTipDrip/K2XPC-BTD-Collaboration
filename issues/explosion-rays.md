---
id: explosion-rays
kind: issue
title: "An explosion casts ten times the rays: half a second to one and a half of 7 to 10 ms frames"
state: open
priority: high
opened: 2026-12-26
updated: 2026-12-26
cards:
  - "[[ray-memory]]"
  - "[[ray-split]]"
  - "[[particles-half]]"
issues:
  - "[[drop-in-long-play]]"
  - "[[spu-work-on-the-gpu]]"
docs:
  - data/explosions-2026-12-26.txt
---
## Now (2026-12-26)

The user, after 12 minutes with the pile gone: "When blowing the canisters, the explosion still makes massive massive set of spikes." and "they were out of view when it happened, and the spikes still showed up".

- **Found** ([data](../docs/data/explosions-2026-12-26.txt)): in all three explosions of the recording the ray jobs go from some 100 to **1,220 rays a frame** and the SPU work from 6 to 7 to **27 to 32 worker-ms**; the main thread waits up to 2.7 ms a frame for the jobs. The card has no more to do.
- Each piece of debris looks for collisions with a ray of its own, seen or not. [[ray-memory]] answers 33 to 41 % of them, 60 % in quiet play. Why less: not looked at (new particles have no way yet; fast ones leave the centimetre round it).
- Not known: how the added 20 to 24 worker-ms divide between the rays (wws04), the update (wws02) and the vertices (wws01).

## Next

1. An explosion that comes every time: the user's route up to the canisters, with a longer burst (`tools/k2xroute.py`), about a minute a run. Then the jobs of each program in it.
2. The larger part first. If it is the rays: the ray cast (an interpreter of byte code, two functions, some 10 us a ray) written natively and held against the engine's own, as with [[visible-native]] and [[skin-native]].

## The small spikes of the same session

+0.66 and -0.66 ms, up to 49 a second, with nothing going on: in the game's frame times only. 0.2 % of the frames at the monitor are off, no present comes late. Nothing to do.
