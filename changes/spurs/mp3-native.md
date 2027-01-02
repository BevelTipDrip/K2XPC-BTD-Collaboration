---
id: mp3-native
title: "KZ_MP3_NATIVE: the MP3 decoders (elf21 stereo, elf22 surround) as whole jobs in C++"
digest: "Equal to the last bit. Sums at the ends of the transform, middle/side and the mono window are doubles rounded to nearest, all else cut off: keep both."
chapter: native
plain: "Music and speech are MP3. Unpacking them was a tenth of all the work beside the main program on a Steam Deck; now it is code of our own."
gain: "279 → 9 us a frame of sound, surround 481 → 21 us (on tape)"
area: spurs
status: active
default: on
confirm: "listen: speech without gaps or noise (the music is the same as the original's to -75 dB, measured 2027-01-02)"
origin: ours
upstream: no
files:
  - runtime/src/mp3.cpp
  - runtime/src/mp3_surround.cpp
  - runtime/src/mp3.h
symbols:
  - as_the_console
  - surround
settings:
  - KZ_MP3_NATIVE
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
  - "[[mix-native]]"
  - "[[job-tapes]]"
  - "[[synth-native]]"
checked: 2026-12-31
---
## What it does

elf21: MPEG-1 layer III by the standard, one frame a job, one or two channels. elf22 is no second decoder: it takes elf21's two channels and some 46 bytes from the frame's spare room and makes six channels of them: twice a frame a transform
over 1,024 samples, 20 bands made as loud as written, back again. Written from the standard and the programs; no code of any other decoder. Formats: the heads of the files.

## Invariants

- What goes on into the next frame is right to the bit: the stream's ring, the ring of main data, overlap, the window's samples.
- 18 KB a job (elf21) and 55 KB (elf22) that the programs write and nobody reads are left alone. Shown by chains of jobs in which the translated program goes on from our state.

## Interactions

- Given back before anything is written: other rates and layers, CRC, intensity stereo, mixed blocks, plain stereo without surround, damaged data, a stream's first frames that are skipped whole, the beginning and end of surround. On tape 1 of 156.
- [[mix-native]] has a decoder of its own for the mixer's module; both follow the same standard.

## Evidence

- Tapes level2 and tasks: elf21 93 of 93, elf22 63 of 63 right, 155 of 156 natively; again in the merged version.
- 48,000 changed frames in chains: all equal; they found two mistakes that the tapes had hidden. 1.26 million damaged ones with guard pages: no fault, nothing written outside.
- In the game with [[mix-native]]: see there.

## History and pitfalls

- 2026-12-31: written by a sub-agent from the translated program (the user: "Let's utilize sub-agents to re-write the remaining SPU functions we found to still be expensive on the steam deck."). In `setup/skin-and-sound-2026-12-31`, on by default there; the PC's test version.
