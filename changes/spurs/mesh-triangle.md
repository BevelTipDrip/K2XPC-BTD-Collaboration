---
id: mesh-triangle
title: "KZ_TRIANGLES=1: Havok's function that makes the shape of one triangle of a mesh, natively in elf01, elf04 and wws04"
digest: "The same function in four programs, two addresses differ. Turned parts and names below 0 go to the original. Also in elf02 (09720), never called: left out."
chapter: native
plain: "Collisions and all rays ask for the level's triangles one by one, and each was put together through a small store and up to six copies. It is read directly now."
gain: "0.41 → 0.02 us a triangle in collisions, 0.30 → 0.02 and 0.53 → 0.04 in the rays; the world's rays 12 % less time"
area: spurs
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - tools/spurecomp/spurecomp.py
symbols: []
settings:
  - KZ_TRIANGLES
tests: []
docs:
  - data/physics-native-2026-12-26.txt
issues:
  - "[[explosion-rays]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[rays-native]]"
  - "[[rays-physics]]"
  - "[[collide-native]]"
checked: 2026-12-26
---
## What it does

`hkpExtendedMeshShape`'s child [inferred from what it does]: from a triangle's name the part of the mesh, three numbers, three corners, scaled and moved, into a triangle shape. The original gets each through a store of lines of 128 and 256 bytes
with a transfer for each that misses; `triangle.cpp` reads them in place. One template, two addresses for each program.

## Invariants

- r3 comes back with the address of the shape.
- The fourth number of each corner is whatever lay on the program's stack: here 0. Nobody may read it.
- The program's store of lines is no longer filled by it. What else looks there fetches for itself.

## Interactions

- [[rays-native]] and [[rays-physics]] call it through the table of shapes, so a native ray gets the native triangle too.
- To compare it in the ray programs switch those two off: inside a native function nothing is compared.

## Evidence

[Data](../../docs/data/physics-native-2026-12-26.txt), A to C.

- **Compared in the game:** 524,288 calls in elf01, 1,048,576 in elf04, 131,072 in wws04, none different. 3 % in elf01 go to the original, hardly any elsewhere.
- Effect: see [[collide-native]]. elf04 537 to 470 worker-ms in an explosion; wws04 no clear change.
- In `work` (04527ba), the play build and the play command since 2026-12-26, night. The four suites pass; none of them runs these programs.

## History and pitfalls

- **brhz and brhnz test bytes 2 and 3 of a register.** Read as bytes 0 and 1 at first, so the wrong flags decided, and nearly every call was handed back without a word in the log. `KZ_NATIVE_CHECK` now says how many are.
