---
id: synth-native
title: "KZ_SYNTH_NATIVE: the synthesiser of the sound (elf19) as a whole job in C++"
digest: "Changes the voices' states where they lie. Equal to the last bit; what no job on tape had shown was tried with changed jobs. Voices of other kinds: translated."
chapter: native
plain: "Every sound that plays was unpacked, filtered and mixed by translated SPU code on copies. Now it is C++ that reads the samples where they lie."
gain: "measured on tape, see the card"
area: spurs
status: active
default: off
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

- [[reverb-native]] listens to the buses it fills.

## Evidence

- Tape level2: 120 of 120 done natively, all equal to the last bit.
- Not in the game yet.

## History and pitfalls

- 2026-12-28: written by a sub-agent from the translated program.
