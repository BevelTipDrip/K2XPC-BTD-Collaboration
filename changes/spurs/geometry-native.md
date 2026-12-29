---
id: geometry-native
title: "KZ_GEOMETRY_NATIVE: the geometry pass's draw list (elf08) as a whole in C++, written where the card reads it"
digest: "The card gets the same to the last bit, also the empty commands between pieces of 16 KB. Shared words only under the line's lock: several parts run at once."
chapter: native
plain: "The list of what to draw was made from 4 MB of data that was copied in and 2 MB copied out again, each frame. Now it is C++ that reads and writes where the data lies."
gain: "3.3 → 0.4 ms a run (on tape)"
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

One run: 1,084 draws, 2 MB of commands in some 60 pieces, 491 jobs for light probes, 411 fragment programs written, 608 vertex programs loaded; 10.3 million SPU instructions as translated. Goes through what is to be seen, sorts it, and
writes each object's commands: how the card is set, vertex and fragment program with their constants, matrices, light, then the draw. Formats: the head of `geometry.cpp`.

- Order: 0 for kind 2, else (18 - bit) * 8192, plus 4096 + distance (at most 4096), or 4096 + (4096 - distance) behind the eye, or nothing for the camera's own things. Stable.
- Fragment programs: constants are written into the code; one is known by its name and a sum of all its constants, 32 kept. Vertex programs: 12 of together 512 instructions, starts over when full. Textures: 16 units.
- A new block: {label with the mark of the block just finished, texture, zcull and vertex caches emptied, gate, jumps}.
- Still translated: 11C50, which starts the lights' task, once a run.

## Invariants

- The same bits in the same places: pieces of 16 KB end at 3FFC bytes, filled up to 16 with empty commands. The first piece after a gate shares its line, so it is written aside and copied at once.
- Shared words are changed under the line's lock (`line_update`) only: with [[list-halves]] several parts run at the same time.
- Matrices that are only passed on keep their -0. Of a word that is changed atomically only the bytes that differ go to what is kept.
- The programs of the card are read in place: nobody changes them while lists are made (none did in 40 runs).

## Interactions

- [[list-halves]]: parts (`ran->half`) are done natively, too. [[particles-before]]: reads what is kept. [[mesh-triangle]] and [[quality-keep]] are parts of the translated program and not needed here. [[lights-early]]: the lights' task is started as before.
- Jobs for the light probes are handed over eight at a time (not while a tape is played): five lines that all workers share are written once instead of eight times.
- Given back: only runs whose transfers are recorded (`KZ_WAITS_TOUCH`). A record that asks for a kind of drawing that its mesh has no program for is left out and logged once (the program reads rubbish there); never seen.
- elf06 and elf07 have nearly the same writer of commands: blocks, programs and streams of this file should serve for them.

## Evidence

- **Steam Deck**, all five native programs together: standing 56.7 to 60.0 fps at full particle rate, 6.15 to 4.85 of 8 threads busy, the main thread 8.8 to 7.3 ms a frame ([data](../../docs/data/deck-native-2026-12-28.txt)).
- In the game, second level, four parts: 1302 to 168 us each, 5.21 to 0.67 worker-ms a frame ([data](../../docs/data/native-jobs-2026-12-28.txt)). Two levels and an explosion without an error, pictures as before.
- Tape `tasks`: 40 of 40 natively and right. Without the player's work at shared lines 2.9 to 3.7 ms as translated, 0.33 to 0.44 natively; with nothing in the cache 4.1 to 4.2 against 0.54 to 0.64.
- 560 runs changed at random in 25 ways, 0 different, 95 % of the code reached. It found one mistake (the -0), and caught six made on purpose.
- Not compared: 28 bytes in each probe job that nobody reads (`Job::unread`).

## History and pitfalls

- 2026-12-28: written by a sub-agent in 51 minutes from the translated program.
