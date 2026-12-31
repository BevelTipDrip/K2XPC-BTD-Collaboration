---
id: decals-native
title: "KZ_DECALS_NATIVE: the marks of bullets and blasts (wws00) as a whole job in C++"
digest: "Marks stay where they lie, only what changes is written. The program wrote them back at its end: nobody is known to look at them in between."
chapter: native
plain: "The marks that shots leave on walls are worked over in every frame; now by code of our own."
gain: "8 to 11 → 2 to 3.5 us a job (on tape)"
area: spurs
status: active
default: off
origin: ours
upstream: no
files:
  - runtime/src/decal_update.cpp
symbols:
  - AddJob
settings:
  - KZ_DECALS_NATIVE
tests: []
docs:
  - data/native-sound-2026-12-31.txt
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[deck-battle]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[job-tapes]]"
checked: 2026-12-31
---
## What it does

wws00 (Gfx.DecalUpdate): 13 runs a frame in the Deck's battle, 0.49 ms, half of it the translated program, a third copies and talk with the job manager. Formats: the head of `decal_update.cpp`.

## Invariants

- Equal to the last bit.

## Interactions

- Given back: marks whose sizes or corners do not add up, more than six planes, a material that the set does not name.

## Evidence

- Tapes level2 120 of 120, tasks 40 of 40, all natively; again in the merged version. 172,000 changed jobs, 0 wrong, 9,000 given back. Of seven mistakes made on purpose six were caught, the seventh changes no result.

## History and pitfalls

- 2026-12-31: written by a sub-agent from the translated program (the user: "Let's utilize sub-agents to re-write the remaining SPU functions we found to still be expensive on the steam deck."). In `setup/skin-and-sound-2026-12-31`, on by default there; the PC's test version.
