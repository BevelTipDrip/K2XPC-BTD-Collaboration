---
id: synth-native
title: "KZ_SYNTH_NATIVE: the synthesiser of the sound (elf19) as a whole job in C++"
digest: "Changes the voices' states where they lie. Equal to the last bit; what no job on tape had shown was tried with changed jobs. Voices of other kinds: translated."
chapter: native
plain: "Every sound that plays was unpacked, filtered and mixed by translated SPU code on copies. Now it is C++ that reads the samples where they lie."
gain: "60 → 6 us a job"
area: spurs
status: active
default: on
confirm: "listen: weapons, steps and impacts as in the original"
origin: ours
upstream: candidate
files:
  - runtime/src/synth.cpp
symbols:
  - Job
settings:
  - KZ_SYNTH_NATIVE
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

A job plays up to 8 voices for 256 samples (5.3 ms) and adds them to the mix: unpacked (ADPCM or 16 bit), brought to their pitch, envelope, curve, up to four filters, then to the buses and the channels. All 8 go through the filters side
by side. Formats: the head of `synth.cpp`.

## Invariants

- Equal to the last bit, as the states go on into the next job: cut off instead of rounded, in the program's order.

## Interactions

- Left to the translated program: voice kinds 2 to 4, samples that arrive in pieces, different formats within a group of four voices, loudness from an angle, filter kind 9, the job that ends a mix when the output is not stereo.
- Needs the rule of [[loads-used]] for buffers that jobs hand on.
- [[reverb-native]] listens to the buses it fills.

## Evidence

- In the game, second level: 0.53 to 0.08 worker-ms a frame ([data](../../docs/data/native-jobs-2026-12-28.txt)).
- Tape level2: 120 of 120 done natively, all equal to the last bit: 57 to 74 us as translated, 4.7 to 7.6 natively.
- 10,000 changed jobs (loops, beginnings and ends, envelopes, all filters, both formats, other channels): found three mistakes that the tape had hidden (the end of a short loop, a voice past its end, the last bit of the shelf filters);
  equal since.
- In the game (branch `feature/native-jobs`, second level, 61 s each, `tools/spu/soundcheck.py`): with both sound programs native the recorded mix has the same level in each channel and in ten bands (within 1 dB) as without, one click each
  in 45 s, no gaps, no number that is none; also with KZ_AUDIO_CHANNELS=6. Not listened to on purpose yet, though it is on in the public releases since 0.1.0.

## History and pitfalls

- 2026-12-28: written by a sub-agent from the translated program.
