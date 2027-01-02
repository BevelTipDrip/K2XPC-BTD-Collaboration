---
id: rays-physics
title: "KZ_PHYSICS_RAYS=1: the ray casts of elf04 (sounds, game logic, physics) through the same native functions as the particles'"
digest: "elf04 has rays-native's two functions at 0D5D8 and 15860, code moved by 8E98. elf02 has the second one too (1FDF0), but nothing ever called it: left alone."
chapter: native
plain: "The rays of the sounds, of the game's logic and of the physics run through a second copy of the particles' ray cast. That copy is now done in C++ too."
gain: "when it was built: 25 → 11 us a ray, on six cores the second level's 1 % low 157 → 162 and 154 → 161 fps; now only for jobs that kdtree-native gives back"
area: spurs
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/raycast.cpp
  - tools/spurecomp/spurecomp.py
symbols: []
settings:
  - KZ_PHYSICS_RAYS
tests: []
docs:
  - data/native-physics-and-player-build-2026-12-26.txt
issues:
  - "[[explosion-rays]]"
  - "[[spu-work-on-the-gpu]]"
depends_on:
  - "[[rays-native]]"
related:
  - "[[native-functions]]"
  - "[[sound-rays]]"
  - "[[kdtree-native]]"
checked: 2027-01-02
---
## What it does

**[[kdtree-native]] casts these rays now, a job at a time, with the cast of [[raycast-native]].** These functions run only in jobs of elf04 that are given back. So `KZ_PHYSICS_RAYS=0` alone compares nothing.

Havok's ray cast was linked into several SPU programs. In elf04 the walk through the world and the byte code of a shape are, instruction for instruction, those of wws04; only the addresses of the code, of the room given out and of the
filter differ. `raycast.cpp` takes them as a set (`Places`) and is compiled once for each program.

## Invariants

- All of [[rays-native]]'s: r0 and r1 given back, the frame below r1, the table of instructions read from the program.
- Its own switch: elf04's rays decide what the game does (can he see me, is there ground), the particles' only where a spark ends.

## Interactions

- [[sound-rays]] decides how many of these rays there are.
- `KZ_NATIVE_CHECK=n` compares them with the original.

## Evidence

[Data](../../docs/data/native-physics-and-player-build-2026-12-26.txt), A and B.

- **Compared in the game:** 65,536 rays, none wrong, 2 with another last bit. 24.6 us a ray, natively 10.8. elf04 0.90 to 0.40 worker-ms a frame in the second level.
- **Six cores**, second level, still, two pairs: 1 % low 157 to 162 and 154 to 161, 0.1 % low 133 to 143 and 136 to 142 fps. Swinging 160 to 167. Shooting: worse in one pair, better in the other. Eight cores: not measured by itself.
- In `work` (120e2a8), the play build and the play command since 2026-12-26, evening. The four suites pass there and on the branch (SPURS: 8,719,666 checks, 0 failed); the SPURS suite does not run this program.

## History and pitfalls

- 2026-12-26: found by comparing the instructions of all programs with wws04's. elf02's copy was in at first and came out: no run ever called it, so nothing could be compared.
