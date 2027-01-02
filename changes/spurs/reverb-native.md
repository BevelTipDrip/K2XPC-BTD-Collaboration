---
id: reverb-native
title: "KZ_REVERB_NATIVE: the reverb of the sound (elf20) as a whole job in C++"
digest: "The result feeds back into the delay lines: one other bit would stay in the sound for good. Keep the order of operations and the cutting off of the last bit."
chapter: native
plain: "The reverb copied a piece of each delay line in and out for every 5 ms of sound. Now it works where the lines lie in memory."
gain: "80 → 7.5 us a job"
area: spurs
status: active
default: on
confirm: "listen: the echo in halls and tunnels"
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
checked: 2026-12-31
---
## What it does

Two jobs for every 256 samples (5.3 ms). 16 delay lines that feed each other: the input goes into a ring, four taps of it are the early echoes, what comes out of the lines goes through three filters each, is mixed (Hadamard) and goes back.
Rings (260 KB in all) and state (6,400 bytes) are read and written in place. Formats: the head of `reverb.cpp`.

## Invariants

- Equal to the last bit, or a difference adds up in the lines: cut off instead of rounded, in the program's order.

## Settings and the two ways round

- **Settings, from +10:** 0 which way round; 4 how loud in all; 8 and C when the echoes come (the first after so many seconds, the others spread over so many); 10 how loud they are; 14 how much of the fourth goes round; 18 how dull they are; 1C seconds until a thousandth is left; 20 how loud the lines are; 24 how dull; 2C and 30 the last two filters.
- **The other way round** (+10 = 1, Blood Meridian): the input goes into the lines directly, added to the first four and subtracted from the second four. Lines 9 to 12, each times half of (4 x 20), are added up in that order, then the input times (4 x 10), fused, then the fourth echo times 14: that goes into the first ring, which is written after the lines. Only the four echoes are heard.
- **State +2C:** how many samples the first ring has run, at most its length. An echo that reaches back further is silent for that job.
- **Still given back,** each with a text of its own in the log, as nothing has shown it: laying out the lines and the jobs until they are full, switched off, a third way round, no echoes or none that goes round, sends to other buses, a filter on the output, loudness for each speaker or not all of them, numbers above 2^40.

## Interactions

- Left to the translated program: lines not yet filled after a start or a changed layout, reverb off or its other mix, sends to other buses, a filter on the output, a narrow direction, an eighth speaker.
- Needs the rule of [[loads-used]] for buffers that jobs hand on: `Job::inout`, never `at()`, for what the job manager stores afterwards.
- `Job::buffer` and `Job::inout` (native.h) came with it: where a job's buffers are, without asking for them, so that a job can still be given back after a look at its input.

## Evidence

- 2026-12-31: tape `blood-reverb` 400 of 400 natively and right (246 before), 69 to 5.7 us a job; level2 120, tasks 40. Chains, each job's result fed to the next, translated and native side by side: 730,000 steps, no difference in any ring (`tools/spu/reverb`).
- Tape level2: 120 of 120 done natively, all equal to the last bit, 80 to 5.5 to 7.6 us. 3,800 changed jobs (`tools/spu/fuzz`): equal.
- In the game (branch `feature/native-jobs`, second level, 61 s each, `tools/spu/soundcheck.py`): with both sound programs native the recorded mix has the same level in each channel and in ten bands (within 1 dB) as without, one click each
  in 45 s, no gaps, no number that is none; also with KZ_AUDIO_CHANNELS=6. Not listened to on purpose yet, though it is on in the public releases since 0.1.0.

## History and pitfalls

- 2026-12-31: **the rest, by a sub-agent** ("Yes, you can work on those three rewrites"). In Blood Meridian 154 of 400 jobs went back without a word, all for one reason. Two copied samples kept their bits only after changed jobs had shown a -0 that became +0.
- The other sound programs gave back without a word, too, in some 120 places: now each says why (`Reasons` in native.h, counted, logged at powers of two).
- 2026-12-28: written by a sub-agent from the translated program.
