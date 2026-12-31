---
id: lights-list-native
title: "KZ_LIGHTS_NATIVE: the lights' list of commands (elf09) in C++"
digest: "Same bits in the same places, by the SPU arithmetic in numbers.h. A copy of a fragment program counts for its block only: a new block makes it anew."
chapter: native
plain: "The list of all lights of a picture was made by translated code on copies. It lies on the way that sets how long a frame takes."
gain: "114 → 24 us a run (on tape)"
area: spurs
status: active
default: off
origin: ours
upstream: no
files:
  - runtime/src/lights.cpp
  - runtime/src/numbers.h
  - runtime/src/lists.h
  - runtime/src/lists.cpp
symbols:
  - mark_pixels
  - lights
settings:
  - KZ_LIGHTS_NATIVE
tests: []
docs:
  - data/native-sound-2026-12-31.txt
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[deck-battle]]"
depends_on:
  - "[[native-functions]]"
  - "[[geometry-native]]"
related:
  - "[[schedule-native]]"
  - "[[shadows-native]]"
  - "[[lights-early]]"
  - "[[list-start]]"
checked: 2026-12-31
---
## What it does

For each lamp, beam or sun: its numbers are written into a copy of its fragment program (2 KB), the pixels it reaches are marked in the stencil, then a ball, a cone or the whole picture is drawn. A light with a shadow has its map drawn first: parameters
for elf13 and elf06 are written, elf13 is started, and a gate stands in this list until they are done. Formats: the head of `lights.cpp`. The writer of commands is the one of [[geometry-native]] (`lists.h`).

## Invariants

- The commands are the same to the last bit; numbers go through the SPU's own arithmetic in the program's order.
- What is shared with elf06, elf07 and elf08 in `lists.*`: a change there needs all their tapes.

## Interactions

- Given back before anything is written: more than 12 samples of a shadow, a sun without steps, an unknown number of a picture, a list over 32,768 lights, a light at address 0. Never on tape.
- Still translated: the function that starts a task, about three times a run.

## Evidence

- Tape tasks: 40 of 40 natively; again in the merged version. 14,400 changed runs, none different; they reach 97 % of the code and found six mistakes that the tape had hidden.
- Programs with 10 and 12 samples are not on the tape.

## History and pitfalls

- 2026-12-31: written by a sub-agent from the translated program (the user: "Let's utilize sub-agents to re-write the remaining SPU functions we found to still be expensive on the steam deck."). In `setup/skin-and-sound-2026-12-31`, on by default there; the PC's test version.
