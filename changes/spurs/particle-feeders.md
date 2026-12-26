---
id: particle-feeders
title: "KZ_PARTICLE_FEEDERS: two programs hand out the particle update's jobs, each from its own part of the list"
digest: "Each needs of its own: the parameters (read from their address when the job starts), a part of the list, a place record. Check flashing with k2xflash."
chapter: split
plain: "One program went through all particle systems and handed out their jobs. It became the slowest link, so now two do it, half each."
gain: "frame 5.9 → 5.3 ms, 1 % low 135 → 142 fps"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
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
checked: 2026-12-23
---
## What it does

Every frame the main thread waits for the particle update before it starts the draw lists. The update's 400 to 600 small jobs are handed out by one program on one SPU, wws03, which took most of the update's time while less than
half of the workers had something to do. sub_4E0750 raises the count of what still runs (+30164 of the manager) and adds that program once (sub_4DF560, called at 4E0B7C). With `KZ_PARTICLE_FEEDERS=n` it is added n times, each
for a part of the list of particle systems.

## Invariants

- **Parameters:** 288 bytes, 48 into the manager; +30 the list, +34 its length. A job reads them from the address it was added with **when it starts**, not when it is added. So each has a copy (guest memory of ours).
- **The place record:** +4 of the parameters, 32 bytes, set by the main thread each frame: +0 the last frame's half of the buffer, +8 this frame's, +C where the next block goes. The program reads it at the start, writes blocks of
  464 bytes one after the other, and writes it back at the end. Two with one record write over each other from the second frame on. Each has its own, and begins in its own part of the half (2 MB); the last has the engine's.
- The count goes up before a job is added that could end first.
- Parts are whole lines of the list (32 systems).

## Interactions

- A frame with very many particles: each program has 2 MB / n for its blocks, and nothing stops it at the end. So when one has filled more than half of its part, the engine's single program does the next 200 frames (one log line, five
  times at most). Seen: 154 to 316 KB of 1,024. Tried with a limit of 64 KB: goes back and forth without a fault. The last program is not looked at, only the others.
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
- Not played by the user yet; one level.

## History and pitfalls

- 2026-12-23: the user's idea ("it might be worth seeing if the particle work could be paralellized", "let's continue try to figure out how to paralellize the particle work"). Four crashes on the way: the whole list for each; the
  parameters put back before the jobs had read them; one place record.
- How it was found: every address both programs wrote (`KZ_WAITS_TOUCH=wws03,wws02` with the recorder on in every frame, a change not kept), and where the two met.
