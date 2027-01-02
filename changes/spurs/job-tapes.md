---
id: job-tapes
title: "KZ_JOB_TAPES: real SPU jobs are recorded with all they read and wrote, and run again without the game"
digest: "Tapes hold game data: captures/ only, never git. Judge a native job by the translated program's line: what is not right there cannot be right with yours."
chapter: measure
plain: "Records real SPU jobs from the game and runs them again without it, first as translated and then rewritten: are the results the same, and how long does each take."
gain: "-"
area: spurs
status: diagnostic
default: off
origin: ours
upstream: no
files:
  - runtime/src/job_tapes.h
  - runtime/src/job_tapes.cpp
  - runtime/src/main.cpp
  - runtime/src/spurs.cpp
symbols:
  - job_tapes::record
  - job_tapes::due
settings:
  - KZ_JOB_TAPES
  - KZ_TAPE_NEAR
  - KZ_ROUNDS
  - KZ_TAPE_COLD
  - KZ_TAPE_WHY
  - KZ_TAPE_RARE
  - KZ_TAPE_EACH
  - KZ_TAPE_DIFFERS
  - KZ_TAPE_UNSET
  - KZ_TAPE_PROFILE
  - KZ_TAPE_RVA
tests: []
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
depends_on: []
related:
  - "[[native-functions]]"
  - "[[loads-used]]"
checked: 2026-12-28
---
## What it does

In the game, `KZ_JOB_TAPES=<file>,<every>,<most>,<program>` writes down every n-th job of each program: local store, registers, and all it got from outside and gave there, in order. `K2XPC.exe --play-tapes <file> [program]` runs each
of them twice without a game: exactly as it went ("same again"), then on memory that looks as it did for the job ("memory right", with the time). `k2xtapes.py` does both. How to use it for a new program:
[spu-rewrite](../../docs/spu-rewrite.md).

## Invariants

- To record, everything native has to be off (`k2xtapes.py record` does that): what a native function reads straight from memory would not be on the tape.
- The worker must lie at a fixed address and the timer must stand still while a job is played: addresses of the local store and the clock are among what the programs keep.
- Lines that others changed while the job ran ("moved"): before each look of the job at such a line, what the others had put there by then is written again (`SpuThread::others`, `line_others` for native code: `Job::look`, `line_update`). A
  conditional store that failed then is not made twice. All lines are compared, also those that the job should not have touched.
- A job that asks for something that is not on the tape stops (`Left`), it does not go on with zeros.

- Bytes that a program never sets (it loads a quadword, changes a part, stores the whole): the translated program runs once more with that room inverted, and only what comes out inverted is left out of the comparison, and counted.

## Interactions

- `KZ_TAPE_COLD=1`: nothing in the cache before the first run. `KZ_TAPE_WHY=1`: names each job that is not right or not native. With [[particles-before]]: what the draw lists would see while an update runs is compared, too.

- KZ_JOBCHECK (upstream) runs a job twice in the game, but only the same translated code; it does not know native jobs.
- The player's process is named K2XPC.exe, too, as the game code asks for that name: `k2xauto.py` tells them apart by the command line.

## Evidence

- 1,468 jobs of 14 programs from the second level (743 MB) and 1,200 of wws02: all the same again, five passes alike, 7 s. Memory right: elf19, elf20, wws24, wws02, wws00 120 of 120, wws02 1,198 of 1,200, all draw-list tasks (elf06, 07, 08, 09, 11, 13)
  40 of 40; of the rest at most 6 of 120 are not (they go on to a job that is not on the tape).
- What is native already: rays 356 to 106 us a job, light 4.8 to 2.5, vertices of particles 13.8 to 6.4.
- Three bad native jobs on purpose (does nothing, writes elsewhere, gives back after writing): all three found.

## History and pitfalls

- 2026-12-28: made for the sub-agents. At first the line of a reservation was not saved, the timer ran, memory of the job before was still there, and the original had write-protected pages: each made jobs differ that did not.
- 2026-12-28, later: the engine's tasks, too (elf13, elf11, elf08, elf09, elf06). They run to their end without a wait. The physics tasks (elf04) wait for events and are left out: the first try stopped the game there.
