---
id: reverb-native
title: "KZ_REVERB_NATIVE: the reverb of the sound (elf20) as a whole job in C++"
digest: "The result feeds back into the delay lines: one other bit would stay in the sound for good. Keep the order of operations and the cutting off of the last bit."
chapter: native
plain: "The reverb copied a piece of each delay line in and out for every 5 ms of sound. Now it works where the lines lie in memory."
gain: "80 → 7.5 us a job"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/reverb.cpp
symbols:
  - Job
settings:
  - KZ_REVERB_NATIVE
tests: []
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[job-tapes]]"
checked: 2026-12-28
---
## What it does

Two jobs for every 256 samples (5.3 ms). 16 delay lines that feed each other: the input goes into a ring, four taps of it are the early echoes, what comes out of the lines goes through three filters each, is mixed (Hadamard) and goes back.
Rings (260 KB in all) and state (6,400 bytes) are read and written in place. Formats: the head of `reverb.cpp`.

## Invariants

- Equal to the last bit, or a difference adds up in the lines: cut off instead of rounded, in the program's order.

## Interactions

- Left to the translated program: lines not yet filled after a start or a changed layout, reverb off or its other mix, sends to other buses, a filter on the output, a narrow direction, an eighth speaker.
- Needs the rule of [[loads-used]] for buffers that jobs hand on: `Job::inout`, never `at()`, for what the job manager stores afterwards.
- `Job::buffer` and `Job::inout` (native.h) came with it: where a job's buffers are, without asking for them, so that a job can still be given back after a look at its input.

## Evidence

- Tape level2: 120 of 120 done natively, all equal to the last bit, 80 to 5.5 to 7.6 us. 3,800 changed jobs (`tools/spu/fuzz`): equal.
- In the game (branch `feature/native-jobs`, second level, 61 s each, `tools/spu/soundcheck.py`): with both sound programs native the recorded mix has the same level in each channel and in ten bands (within 1 dB) as without, one click each
  in 45 s, no gaps, no number that is none; also with KZ_AUDIO_CHANNELS=6. Not listened to yet.

## History and pitfalls

- 2026-12-28: written by a sub-agent from the translated program.
