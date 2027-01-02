---
id: particle-feeders
title: "KZ_PARTICLE_FEEDERS: two programs hand out the particle update's jobs, each from its own part of the list"
digest: "Off (1) since feeder-native: one native program is enough. With more, each needs its own parameters, list part, place record and an area of full size."
chapter: split
plain: "One program went through all particle systems and handed out their jobs. It became the slowest link, so two did it, half each. Written anew in C++ one is enough, and it is one again."
gain: "before the native one: frame 5.9 → 5.3 ms, 1 % low 135 → 142 fps; with that one nothing"
area: spurs
status: superseded
default: off
superseded_by: "[[feeder-native]]"
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/particles.cpp
symbols:
  - sub_004DF560
settings:
  - KZ_PARTICLE_FEEDERS
tests: []
docs: []
issues:
  - "[[main-thread-waits]]"
depends_on: []
related:
  - "[[particles-late]]"
  - "[[ray-memory]]"
checked: 2027-01-02
---
## What it does

**Not at work in our builds:** the table has `KZ_PARTICLE_FEEDERS=1`, the engine's own number ([[feeder-native]] does in 0.1 ms what each of two translated ones did).

Every frame the main thread waits for the particle update before it starts the draw lists. The update's 400 to 600 small jobs are handed out by one program on one SPU, wws03, which took most of the update's time while less than
half of the workers had something to do. sub_4E0750 raises the count of what still runs (+30164 of the manager) and adds that program once (sub_4DF560, called at 4E0B7C). With `KZ_PARTICLE_FEEDERS=n` it is added n times, each
for a part of the list of particle systems.

## Invariants

- **Parameters:** 288 bytes, 48 into the manager; +30 the list, +34 its length. A job reads them from the address it was added with **when it starts**, not when it is added. So each has a copy (guest memory of ours).
- **The place record:** +4 of the parameters, 32 bytes, set by the main thread each frame: +0 the last frame's half of the buffer, +8 this frame's, +C where the next block goes. The program reads it at the start, writes blocks of
  464 bytes one after the other, and writes it back at the end. Two with one record write over each other from the second frame on. Each has its own; the last has the engine's.
- **The area:** nothing stops a program at the end of a half, and one uses up to 1,052 of its 2,048 KB. So each program but the last has two halves of its own (2C000000, 4 MB each, `mem_alloc_at`), used in turns. Never a part of the engine's half.
- **Never more parts than programs:** the size of a part is rounded up, not down.
- The count goes up before a job is added that could end first.
- Parts are whole lines of the list (32 systems).

## Interactions

- [[list-halves]] has 2D000000 to 2E000000, [[particles-half]] 2E000000 to 2F000000. More than five programs would not fit below them.
- Hooks sub_4DF560: the game code is built anew.

## Evidence

- What wws03 does in a frame: 10,412 transfers ([data](../../docs/data/game-arch-2026-12-23.txt)); 79 % of its time in its own code.
- **Run 2026-12-23**, jobs recorded, smoky / light ([data](../../docs/data/particle-feeders-2026-12-23.txt)): the longest of the programs 1.64 / 1.44 ms with one, 0.76 / 0.69 with two, 0.66 / 0.55 with three; the update from start to end **2.03 / 1.73, 1.31 / 1.14**,
  1.27 / 1.11.
- **No flashing**, by the draws of each frame (`tools/k2xflash.py`): from one frame to the next they change by 1 / 7 / 21 (p50, p90, p99, smoky) with two as with one (1 / 7 / 20); in [[particles-late]], where the user saw the particles
  flash, by 33 / 78 / 108. Pictures: smoke, fire and debris there.
- **Two pairs of runs, 35 s a view**, the second in the other order, before the limiter, all other switches on, one program against two: smoky view p50 5.87 and 5.89 to **5.29 and 5.24 ms**, 1 % low 135 and 134 to **142 and 142 fps**,
  0.1 % low 124 and 118 to 129 and 128, but frame to frame p99 2.20 and 2.29 to 2.65 and 2.65 ms. Light view 1 % low 179 and 171 to **193 and 187**, 0.1 % low 149 and 156 to 160 and 152, frame to frame 2.18 and 2.20 to 1.70 and 1.80,
  frames 1 ms over the middle 4.0 and 5.3 to 2.3 and 3.2 a second; long frames a tick 0.27 and 0.36 to 0.15 and 0.21.
- SPURS suite off and on: 0 failed (it does not run this program).
- Played by the user on 2026-12-26, ten minutes, before the areas: ended as above.

## History and pitfalls

- 2027-01-02: superseded by [[feeder-native]]. Measured with it: 1 % / 0.1 % low while shooting 158 / 144 with one program, 156 / 140 with two (one run each, 2026-12-28).
- **2026-12-26: the shared half ended the game** (the user: "the game eventually crashed after maybe 15 minutes of play"; [data](../../docs/data/particle-areas-2026-12-26.txt)). From 385 systems on the list went into three parts, not two; a third of the half was too
  small for the second program, and its blocks lay over the newest system's. sub_4DE1A8 then followed that system's list. The check for "more than half full" had looked at the first program only. Own areas since 884b3d5; also in the clean
  series (its sixth step had the same fault; `cpu-series-16` on the fork is corrected, `cpu-series` and `cpu-series-15` are not).
- Forced it ended in 20 of 25 runs, with own areas in none of 12. **Four explanations before this one fitted the stack as well.** What decided it was a log of every transfer into the half, with program and thread, for the broken block.

- 2026-12-23: the user's idea ("it might be worth seeing if the particle work could be paralellized", "let's continue try to figure out how to paralellize the particle work"). Four crashes on the way: the whole list for each; the
  parameters put back before the jobs had read them; one place record.
- How it was found: every address both programs wrote (`KZ_WAITS_TOUCH=wws03,wws02` with the recorder on in every frame, a change not kept), and where the two met.
