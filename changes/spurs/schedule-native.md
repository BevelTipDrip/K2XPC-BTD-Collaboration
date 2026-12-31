---
id: schedule-native
title: "KZ_SCHEDULE_NATIVE: the order of the draw lists (elf11) in C++"
digest: "It never waited on tape: its time was fetching some 1,390 records of 240 bytes, of which four in five need two words. Read them where they lie."
chapter: native
plain: "A small program looks through everything that is to be seen and says which lists are made next. It copied each thing whole to look at two words of it."
gain: "70 → 8 us a run (on tape)"
area: spurs
status: active
default: off
origin: ours
upstream: no
files:
  - runtime/src/schedule.cpp
  - runtime/src/lists.h
symbols:
  - schedule
settings:
  - KZ_SCHEDULE_NATIVE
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
  - "[[lights-list-native]]"
  - "[[geometry-native]]"
  - "[[forward-native]]"
  - "[[visibility-native]]"
checked: 2026-12-31
---
## What it does

Runs once elf13 has said what the camera sees: starts the geometry pass (elf08), takes out what the forward pass draws (transparent things, particles), puts it in order (16 steps; within each as it comes, front to back or back to front) and starts elf07 twice.

## Invariants

- The order is stable and the same as the program's.

## Interactions

- [[lights-early]], [[list-halves]]: read in the code, nothing is in the way.
- Still translated: the function that starts a task, about three times a run.

## Evidence

- Tape tasks: 40 of 40 natively; again in the merged version. 24,800 changed runs, none different.
- That it starts the lights itself, or waits for elf13, only changed runs show.

## History and pitfalls

- 2026-12-31: written by a sub-agent from the translated program (the user: "Let's utilize sub-agents to re-write the remaining SPU functions we found to still be expensive on the steam deck."). In `setup/skin-and-sound-2026-12-31`, on by default there; the PC's test version.
