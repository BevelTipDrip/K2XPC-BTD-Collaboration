---
id: views-shared
title: "KZ_VIEW_SHARE: idle workers take batches of a long visibility run"
digest: "All is joined at the first 0DDC0 of a run (its $4 is 64 bits: the address is word 1). What helpers read must not move: batch has all its places from the start."
chapter: split
plain: "Finding out what can be seen was done batch by batch on one core while others had nothing to do. Now idle cores take batches, and the results are put together in the old order."
gain: "The two long visibility runs of a frame 1.0 to 0.63 ms together, the chain of draw lists about 0.3 ms shorter; exact. With the shadow lists in parts and no frame limit the lows gain 23 to 28 fps on 8 cores"
area: spurs
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/visible.cpp
  - runtime/src/spurs.cpp
  - runtime/src/spurs.h
symbols:
  - help_sights
  - put_aside
  - all_done
settings:
  - KZ_VIEW_SHARE
tests: []
docs:
  - data/visibility-step-2026-12-27.txt
issues:
  - giant-ticks
depends_on:
  - visible-native
  - quality-keep
related:
  - ray-split
  - list-halves
checked: 2026-12-27
---
## What it does

A run of elf13 calls our native function (08FD0) for one batch of boxes after the other. It looks at nothing they find until 0D460, where it stores the rest of its lists and their numbers. So what a batch reads of the local store is put
aside (`places`: planes, views, volumes, camera; kept once while it stays the same, some 8 KB; and the boxes), in pieces of 48 boxes, and the program goes on. From 96 boxes on up to three sleeping workers are woken. Whoever has nothing
to do takes pieces, each with a local store of its own that has the same things in the same places, so `Work` runs there unchanged, the engine's interpreter included. At the end the worker itself does what is left.

The first call of 0DDC0 in a run stores the number of objects: there all is put into the lists, in the order of the pieces. The program has read that number and the state of the objects' list just before, so both are put right there.
0: one after the other. 2: each batch also on a copy, without writing, and compared. 3: by turns of two seconds.

## Invariants

- No batch needs what another finds. Counted in 24 million objects: in the picture's run (bits 100) none comes twice; in the shadows' (300) many have this frame's number already, but with bit 200 the choice of the level does not ask for
  it. No volume has a result to begin with.
- While pieces are open to others, nothing that they read may move: `batch` has all its places from the beginning, scenes are pointers.
- A worker's spare store belongs to one run (`SightsAt::run`): another number, and the program's constants are copied again.
- The recorder of memory (`touch`), KZ_VISIBLE_CHECK and batches left to the engine: first all that was put aside, then those, so the order stays.

## Interactions

- [[ray-split]] uses the same `Shares`; batches go first, as the frame waits for them.
- [[hzb]], [[quality-keep]]: run on the helpers as well; both have shared tables.

## Evidence

[Data](../../docs/data/visibility-step-2026-12-27.txt). In `work` since 2026-12-28. The lows without a limit: measured together with [[shadow-parts]]. Alone, two runs of 130 s of shooting without a limit: 226/187 and 222/191 fps, no crash.

## History and pitfalls

- 2026-12-27, first form: the first six batches at once and whole batches as pieces: 18 % shorter only, as the first are the largest and one batch can take 0.15 ms.
- Runs that record every piece slow down the shared side: two of them showed better lows, two worse. Without recording there is no clear difference.
- 2026-12-29: the helpers rounded to the nearest where the SPU cuts off: one thing at the edge of the view in some 600 pictures decided otherwise. Corrected in bbc0da1 (feature/native-visibility); `work` and the open pull request #152 still have it.
