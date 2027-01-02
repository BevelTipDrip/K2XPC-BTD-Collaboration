---
id: native-manager
title: "KZ_MANAGER_NATIVE: jobs that are native themselves are taken from the list and run without the translated job manager"
digest: "All doubts before take(): then the job is this worker's. Taken and its number set in one store. List empty: lower the ready count, look again. =2 is a test."
chapter: native
plain: "The game's job manager copied program and data of every job into a small memory first. Nearly all jobs are done natively now and need none of that. They are taken straight from the list."
gain: "62 of 100 jobs without the translated manager; the managers on the PC 0.47 → 0.26 ms a frame, on the Steam Deck 3.4 → 2.1 (one pair, to be confirmed)"
area: spurs
status: active
default: on
origin: ours
upstream: no
files:
  - runtime/src/manager.h
  - runtime/src/spurs.cpp
  - runtime/src/spurs.h
  - runtime/src/native.cpp
  - runtime/src/native.h
symbols:
  - ByHand
  - COVERS
  - man_select
  - taken_already
  - translated_manager
settings:
  - KZ_MANAGER_NATIVE
tests:
  - tests/manager
docs:
  - spu-rewrite.md
  - data/cheaper-work-2026-12-31.txt
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[deck-battle]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[skin-groups]]"
  - "[[particle-groups]]"
  - "[[loads-used]]"
checked: 2026-12-31
---
## What it does

It steps in where a worker begins with a list (`run_policy`), before the translated manager is even loaded. The loop: look at the next entry and its commands, settle all doubts, take it, run it, report it, ask the scheduler, next (`manager.h`; what goes round a job is `ByHand`).

- **Covered:** wws00 to 05, 23 and 24, each only while its native version is on. Commands: rooms of one buffer, inputs plain or from a list, release, run: the forms that the tapes show.
- **An entry it does not do:** the translated manager starts as always and takes it itself. When it asks what comes next and the next one is for the loop, it is told that the worker is wanted elsewhere (`man_select`) and leaves by its own way out.
- **A job that the native program refuses after it was taken:** the translated manager is started at 030A8, where it has just taken an entry, with that one in hand (`taken_already`).
- Still the old way: the sound programs (wws27, elf19 to 22: they hand buffers on in the local store), post effects, entries of kinds 2 to 4, commands that store after the job.

Off by itself with job tapes, KZ_JOBCHECK, KZ_LOADS_CHECK and KZ_LOADS=0. The log tells at each doubling how many jobs went which way, and why.

## Invariants

- The translated manager holds up to three more jobs while one runs, and the next is taken during the running one's +44 call. So the loop may stand in only before it starts or after it has left.
- A job is taken and the worker's own number set in one store of 16 bytes: the main thread waits for the smallest of "taken" and the workers' numbers and reads "taken" first.
- The list is empty: the ready count is set to 0 by an exchange (a full fence), then a second look, and back if something came. wws03 skips its store when the count already stands, so the fence is needed.
- All doubts about a job are settled before it is taken; no job waits for one that is still to begin ([[particle-groups]]).
- Two kinds can only be done natively while [[particle-groups]] is on: an update with several systems, and the particles' manager that makes them. They must never be given back.

## Interactions

- Round a native job as before: [[ray-split]], what was before ([[particles-before]]), the recorders and counters.
- [[skin-groups]]: a run that takes its neighbours counts as one job.
- **`KZ_MANAGER_NATIVE=2` is a test:** each 16th job of a worker is given back, to try the rare way out under load.

## Evidence

- `tests/manager` (no code of the game): six workers, natively, as a model of the translated manager, and from one to the other, on lists that run dry, fill up, have barriers and are used again: 4.6 million jobs, each once. Of twelve deliberate errors it notices nine.
- Taped jobs through the real `run_policy` with the real translated manager (a test of the sub-agent's, not in the repository): 1,234 native jobs on a list the same as alone but for one byte nobody uses; 733 mixed lists; six workers on one list, 3.8 million jobs: right.
- In the game ([data](../../docs/data/cheaper-work-2026-12-31.txt), 6): PC second level, managers 0.47 to 0.26 and 0.19 to 0.09 ms a frame; Steam Deck, way to the bridge, 3.4 to 2.1, all jobs 22.6 to 21.4. 62 % of a million jobs went without the translated manager; most of the rest are the sound's.
- With `=2` on the Deck: the way to the bridge and the explosion, no error (after the correction below).

## History and pitfalls

- 2026-12-31: written by a sub-agent after the user's "I also think the native job manager and cheaper drawing are worth it".
- With `=2` the game froze while loading (the user saw it: "it froze on the loading screens"), and on the Deck it stopped with "is no list of particle systems": given back were an update with several systems, of which the translated program does only the first, and the particles' manager, whose translated version makes jobs of the old form. Both only in the test mode; they are spared now.
- On Linux it did not build at first (a missing header), and three runs went by with the version before. The build script now stops.
