---
id: physics-native
title: "The physics' two SPU programs, collide (elf01) and integrate (elf00), natively"
digest: "Being written (branch feature/native-physics). Run times of elf00, elf01, elf04 hold their waiting: on the Deck 1.4 to 8.8 ms of work, not 2.3 to 13.7."
chapter: native
plain: "What falls, flies and collides is worked out by two programs that the main thread waits for. In an explosion a long frame waits for them."
gain: "being written, not measured yet"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/tape_profile.cpp
symbols: []
settings: []
tests: []
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[deck-pacing]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[job-tapes]]"
  - "[[collide-native]]"
checked: 2026-12-29
---
## What it does

**Being written; nothing native yet.** Read in the code so far:

- One run is the whole task: a job from Havok's queue, done, the next; with an empty queue it sleeps on a semaphore's line and keeps its worker.
- Collide: a job is a list of pairs. For each pair some 1.4 KB come in, one transfer after another, of which a part is used. Four kinds: convex against convex, against a list, against a level mesh; mesh against mesh. Debris against the level should be the third [inferred].
- Integrate: sums per body, equations per contact, solver, moving the bodies. Each phase is a job of its own and goes through the queue's lock twice.

Order of work: tape and profile by function; moving the bodies; collide's first three kinds; the rest of integrate; mesh against mesh and the lock only if the profile asks for them. The queue, its lock and the waits stay translated.

## Invariants

- A task without a buffer of its own crashes ([[physics-tasks]]). Physics feeds itself: exact to the bit, or shown to do no harm.
- Nothing from any Havok SDK: only what the translated program shows.

## Interactions

- [[collide-native]], [[mesh-triangle]]: inner functions, native already. [[physics-first]], [[physics-awake]]: the order and the waiting of these tasks.

## Evidence

- Work alone on the Steam Deck, calm to slow frames: collide 0.9 to 6.5 ms, integrate 0.5 to 2.3 ([data](../../docs/data/deck-pacing-2026-12-28.txt)). The main thread waits 0.9 to 4.5 ms for the step.
- The recorder without the game: 900 made-up runs, 450 of which had to wait: 900 the same again, 900 right in memory. No physics job was among them.

## History and pitfalls

- 2026-12-29: begun by a sub-agent. Tapes: `KZ_JOB_TAPES=FILE;1;120;elf00+elf01`, only when named (2205b66, 212644a). `KZ_TAPE_PROFILE=1` in the player: time by function (07d4a86). What stopped the game with elf04 on tape (read in the code, not tried again): the recorder ended the program at its question for the count of the event channel, which comes before each wait.
- 2026-12-29: three tapes, 120 runs of each program on each (`physics`: canisters blown up; `physics-ragdolls`; `physics-calm`). As translated, elf00 / elf01: 96 / 599 KB read a run, 100 / 555 us, in the game 244 / 975 us of which 13 / 145 waiting. No stop of the game in five recordings.
