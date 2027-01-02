---
id: collide-native
title: "KZ_COLLIDE=1: the largest function of Havok's collision program (elf01 23878), natively: the triangles of a shape near a box"
digest: "MOPP byte code again, with a box: whole numbers only, calls nothing. The names' order counts: the first half before the second. Exact, 4 times as fast."
chapter: native
plain: "For each piece of debris the physics looks for the triangles of the level around it. That search, a byte code read one byte at a time, is now written in C++."
gain: "1.9 → 0.4 us a search; with mesh-triangle the collision program 22 % less time, the wait for a physics step in an explosion 1.45 → 1.24 ms"
area: spurs
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - tools/spurecomp/spurecomp.py
symbols: []
settings:
  - KZ_COLLIDE
tests: []
docs:
  - data/physics-native-2026-12-26.txt
issues:
  - "[[explosion-rays]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[rays-native]]"
  - "[[mesh-triangle]]"
checked: 2026-12-26
---
## What it does

A mesh's tree is Havok's MOPP byte code; [[rays-native]] goes through it with a ray, elf01 with a box. `collide.cpp` reads it where it lies in the game's memory. The original fetches pieces of 512 bytes, looks each up again after every
branch, reads a byte as 16 bytes, a rotation and a mask, and copies 192 bytes whenever an instruction changes the scale or the names.

## Invariants

- The order of the names in the list: of two halves that both count, the first one first.
- The end of the box is one higher in the numbers of a part (`>> shift`, plus 1), not in those of the whole (CUT24).
- When the list is full (+20), nothing more is written and the search goes on.
- An instruction it does not know ends the game with its number.

## Interactions

- The properties (instructions 60 to 6B) are skipped: nothing in this program reads them.

## Evidence

[Data](../../docs/data/physics-native-2026-12-26.txt), A to C.

- **Compared in the game:** 524,288 calls, none different; 0.44 us against 1.89.
- Alone: elf01 8 % less time, no shorter step. **With [[mesh-triangle]]:** elf01 335 to 260 worker-ms in an explosion, the main thread's wait 1.43 to 1.48 before, 1.31 and 1.16 with both; present calls over 4.7 ms 20 to 15, 0.1 % low 163 to 171, then 175 and 179.
- **Six cores:** 1 % low in the explosion 148 to 158 and 159, frames over 4.7 ms 94 and 99 to 68 and 76; the longest frame and the 0.1 % low no clear change.
- In `work` (85ba965), the play build and the play command since 2026-12-26, night. The four suites pass; none of them runs this program.

## History and pitfalls

- 2026-12-26: the user: "I think the memory copies and SPU overhead have been under-extimated a bit", and, after [[physics-tasks]]: "is rather pursue making the physics work cheaper".
