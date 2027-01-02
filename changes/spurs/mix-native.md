---
id: mix-native
title: "KZ_MIX_NATIVE: the sound mixer (wws27) with its MP3 module as a whole job in C++"
digest: "Only entry 30 is a job; the other ten are functions its modules call. 93 % of the time is in 2 % of the runs: older tapes had caught none of those."
chapter: native
plain: "The mixer that puts music, speech and effects together, now code of our own."
gain: "82 → 9 us a mix (on tape)"
area: spurs
status: active
default: on
confirm: "listen: speech, weapons and explosions as in the original (the music is, measured 2027-01-02)"
origin: ours
upstream: no
files:
  - runtime/src/mix.cpp
  - runtime/src/mp3s.cpp
  - runtime/src/mp3s.h
symbols:
  - as_the_console
  - later
settings:
  - KZ_MIX_NATIVE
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
  - "[[mp3-native]]"
  - "[[synth-native]]"
  - "[[reverb-native]]"
  - "[[job-tapes]]"
checked: 2026-12-31
---
## What it does

A run makes 256 samples in six channels: it goes through a list of commands (fetch and store a block, push and pop a bus, run a module, mix with a matrix of loudness). Of its modules wws31 is an MP3 surround decoder with a resampler,
wws26 and wws25 fade. One run in 4.5 unpacks a frame. Formats: the heads of the files.

## Invariants

- Equal to the last bit: cut off in the program's order. The compiler rounds constant expressions to nearest; such inputs are hidden from it (`later()`).
- The 128 bytes in which the program writes its own time are not compared.

## Interactions

- Given back before anything is written: a fade in progress, a song's beginning or end, a frame that goes over into the next 64 KB, the first frame of each such piece (some 3 % of the frames), bit reservoir, intensity stereo, CRC, other
  rates, commands 1, 9 and A.

## Evidence

- Tape mixer 2,500 of 2,500 (45 of 45 whole jobs natively), level2 120 of 120, tasks 40 of 40; again in the merged version. 15,303 changed jobs equal, 5,697 given back; five mistakes found on the way.
- In the game, 116 s on the way to the bridge, sound recorded with and without this and [[mp3-native]] ([data](../../docs/data/native-sound-2026-12-31.txt)): no number that is none, 0 and 1 clicks, no more silence, loudness in ten bands within 2 dB. Not listened to on purpose yet, though it is on in the public releases since 0.2.0.

## History and pitfalls

- 2026-12-31: written by a sub-agent from the translated program (the user: "Let's utilize sub-agents to re-write the remaining SPU functions we found to still be expensive on the steam deck."). In `setup/skin-and-sound-2026-12-31`, on by default there; the PC's test version.
- Unpacked frames on tape: only 8, all of one kind of block; the others were tried with changed jobs only.
