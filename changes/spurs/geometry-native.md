---
id: geometry-native
title: "KZ_GEOMETRY_NATIVE: the geometry pass's draw list (elf08) as a whole in C++, written where the card reads it"
digest: "Being written. The card must get the same to the last bit, also the empty commands between pieces of 16 KB. Paths that the tape does not take are not tried yet."
chapter: native
plain: "The list of what to draw was made from 4 MB of data that was copied in and 2 MB copied out again, each frame. Now it is C++ that reads and writes where the data lies."
gain: "4.4 → 0.6 ms a run (on tape)"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/geometry.cpp
symbols: []
settings:
  - KZ_GEOMETRY_NATIVE
tests: []
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[list-halves]]"
  - "[[particles-before]]"
  - "[[mesh-triangle]]"
  - "[[quality-keep]]"
checked: 2026-12-28
---
## What it does

One run: 1,100 draws, 2 MB of commands. Goes through what is to be seen, sorts it, and writes each object's commands: how the card is set, vertex and fragment program with their constants, matrices, light, then the draw. Formats (records,
meshes, programs, constants, parameters, blocks of 256 KB filled from both ends): the head of `geometry.cpp`.

## Invariants

- The same bits as the program, in the same places: it wrote in pieces of 16 KB, each filled up to 16 bytes with empty commands.

## Interactions

- [[list-halves]] (several runs at once on parts of the list), [[particles-before]] (reads of what may be kept), [[mesh-triangle]] and [[quality-keep]] (native parts inside the translated program): being worked on.

## Evidence

- Tape `tasks` (40 runs, second level): 40 of 40 leave the same in memory, 0.6 ms instead of 4.4 (the PC was busy: 1.8 to 4.4 as translated).
- Not in the game yet.

## History and pitfalls

- 2026-12-28: a sub-agent's work, not finished.
