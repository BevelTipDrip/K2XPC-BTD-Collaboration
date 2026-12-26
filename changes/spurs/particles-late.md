---
id: particles-late
title: "KZ_PARTICLES_LATE: the draw lists begin without waiting for the particle update (rejected)"
digest: "Rejected: particles flash, as elf13/elf11 need this frame's update. sub_4E0E00 also frees objects: never run it while draw lists are written."
chapter: waits
plain: "Begin the draw lists without waiting for the particles, with no copy of the old state."
gain: "none: all smoke flashed, as half of the state was old and half new. particles-before is what came of it"
area: spurs
status: rejected
default: off
origin: ours
upstream: no
files:
  - runtime/src/particles.cpp
  - runtime/src/spurs.cpp
symbols:
  - sub_004E0E00
  - sub_00050580
  - particles_done
settings:
  - KZ_PARTICLES_LATE
tests: []
docs: []
issues:
  - "[[main-thread-waits]]"
depends_on: []
related:
  - "[[lights-early]]"
  - "[[frame-ahead]]"
checked: 2026-12-23
---
## What it does

Only on branch `feature/particles-late`, not in `work`. In every frame the main thread waits for the particle update (sub_4E0E00) before it starts the draw lists (sub_51BC00). With the switch it goes on, elf13 and elf11 run
beside the end of the update, elf07 and elf08 wait for it, and sub_4E0E00 runs after the draw lists.

## Invariants

- sub_4E0E00 is more than a wait: it carries out what was put off during the update, such as deleting particle systems and taking them out of the scene. Never while draw-list tasks read the scene.
- Five functions finish a running update when they meet one (+30174 of the manager); sub_2578D0, the game's logic, does so first thing after the draw lists have been started.

## Interactions

- With the finish in sub_2578D0 waiting for the draw lists, the logic no longer runs beside them.

## Evidence

- **What the visibility tasks read of the update's results** ([data](../../docs/data/particle-update-2026-12-23.txt)): a record of 240 bytes for each particle system, which hardly changes (in 7,202 pairs a frame apart only a count
  at +D8, in 11 %), **and blocks of 128 bytes that lie in larger lists**, some 100 a frame, whose meaning is not known. I took the records for all of it; the picture said otherwise.
- **Run 2026-12-23**: without the wait in sub_2578D0 a crash after 7 s (elf08, a record whose memory had been freed and used again). With it no crash, but the user, watching: "it looks like all smoke and particle effects are flashing FYI".
- Smoky view p50 5.85 to 5.01 ms (partly, perhaps, because particles were missing), 1 % / 0.1 % low 134 / 121 to 127 / 108 fps, frame to frame p99 2.22 to 3.41 ms; light view 1 % low 178 to 153 fps.

## History and pitfalls

- 2026-12-23: built, run, rejected. What could still work is a shorter update, not a skipped wait.
