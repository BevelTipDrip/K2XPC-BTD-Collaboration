---
id: rays-native
title: "KZ_RAYS_NATIVE=1: the two large functions of the particles' ray casts (wws04), natively"
digest: "The walk (06C58) and the shapes' byte code (0C9C8) read the game's memory directly. Give r0 and r1 back. Same answers; the normal's last bit once in 10,000."
chapter: native
plain: "Every spark looks with a ray whether it hits something, ten times as many in an explosion. The search through the level and through each shape is now written in C++."
gain: "when it was built: 20 → 8 us a ray; an explosion on eight cores: 1 % low 145 to 167 → 219 fps, on six cores 101 → 157; now only for jobs that raycast-native gives back"
area: spurs
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/raycast.cpp
  - runtime/src/native.cpp
  - tools/spurecomp/spurecomp.py
symbols: []
settings:
  - KZ_RAYS_NATIVE
tests: []
docs:
  - data/explosions-2026-12-26.txt
issues:
  - "[[explosion-rays]]"
  - "[[spu-work-on-the-gpu]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[ray-memory]]"
  - "[[ray-split]]"
  - "[[raycast-native]]"
checked: 2027-01-02
---
## What it does

**[[raycast-native]] does this work now, as a whole native job** with a cast of its own. These two functions run only in jobs of wws04 that are given back (none was in the game so far). So `KZ_RAYS_NATIVE=0` alone compares nothing.

A ray of a particle goes through two trees, and the program (Havok's, for an SPU) spent three quarters of its time on them:

1. **06C58, the world**: nodes of 8 bytes, cut along one axis each, two overlapping halves; at a leaf a box with 16-bit numbers, then a call to cast the ray at the thing in it.
2. **0C9C8, a shape of triangles**: a byte code (MOPP) in pieces of 512 bytes. Each instruction cuts what is left or names a triangle.

The original fetches both in blocks into a small store of its own and looks through that for every node; every byte is a load of 16 bytes, two shifts and a mask. `raycast.cpp` reads them where they are. What comes after (the triangle, the filter, the thing's own frame)
is still the program's code, called from here.

## Invariants

- r0 and r1 as they were ([[native-functions]]): forgotten at first, it ended the game as soon as one ran inside the other.
- The program's own order of sums, fused multiply-adds, its division with one Newton step (`kz::spu::recip`, `rsqrt`), under the SPU's rounding.
- The frame below r1 (496 and 672 bytes) with the way back at its foot: the functions called write into it. The end of the room given out (11AF0) moves as in the original.
- The table of instructions is read from the program (CA6C) and goes by the addresses of its code. An address that is not known ends the game with its number.

## Interactions

- [[ray-memory]] and [[ray-split]] decide which rays are cast and by whom; this is the cast itself.
- `KZ_NATIVE_CHECK=n` compares the walk with all that it calls. A comparison inside a comparison is left out since then (`native.cpp`).

## Evidence

[Data](../../docs/data/explosions-2026-12-26.txt), F to H.

- **Compared in the game:** 131,072 rays with the walk alone, none different; 65,536 with both, none wrong, 5 with another last bit in the normal. 20.6 us a ray, natively 8.3, what it calls included.
- **The canisters, the same way and shots, two runs each:** 30 and 22 frames over 6.2 ms without, **0 and 0 with it**; 1 % low 145 and 167 to 219 and 218, 0.1 % low 107 and 107 to 184 and 190 fps, longest 9.9 and 10.6 to 5.6 and 5.7 ms. The explosion was there in all: the particles' buffer full in each,
  and in two recorded runs 776 rays a frame without and 887 with it, wws04 8.9 and 5.3 worker-ms.
- **Six cores** (one run each): 98 to 29 long frames, 1 % / 0.1 % low 101 / 78 to 157 / 115.
- **Second level** (one run each): still 210 / 178 to 223 / 197, change from frame to frame 1.17 to 0.65 ms; swinging and shooting no clear change.
- **What it leaves** (stricter, [data](../../docs/data/native-physics-and-player-build-2026-12-26.txt), I): in the 3 s after the explosion the present calls over 4.7 ms went from 74 to 20, 1 % low 126 to 182, 0.1 % low 95 to 164 fps. Still a block of
  spikes in the graph, as the user saw.
- Suites pass; the SPURS suite does not run this program. **Played by the user, 20 minutes, 2026-12-26, 18:38**: "probably one of the biggest frametime stability/performance gain since ambient occlusion"; nothing wrong seen. In `work` (4e75ada) and the play build since then.

## History and pitfalls

- 2026-12-26: written after [[explosion-rays]] was found. The first tests of an explosion were useless: the player died on the way or the shots missed. Since then with the cheats for life and ammunition in the test's own copy of the settings, and a steady aim.
- Left in a cast ray (11 us in an explosion, with its share of the job): the triangle (08408 and its test), the thing's frame (05C00), the job round it. Not measured one by one yet.
