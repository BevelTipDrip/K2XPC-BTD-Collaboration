---
id: light-probes
title: "KZ_LIGHT_PROBES=1: the light on moving objects (wws05), natively"
digest: "Two functions, 044B0 and 04C98: 1.0 us a call, not 4.2, exact but for the last bit. Keep the program's order of the nine terms: another rounds differently."
chapter: native
plain: "The light that falls on moving objects, written in C++. The first function made with the framework from the start."
gain: "2.7 → 1.5 ms of worker time a frame; frames unchanged"
area: spurs
status: active
default: off
origin: ours
upstream: no
files:
  - runtime/src/probes.cpp
symbols: []
settings:
  - KZ_LIGHT_PROBES
tests: []
docs: []
issues:
  - spu-work-on-the-gpu
depends_on:
  - native-functions
related:
  - particle-vertex
checked: 2026-12-25
---
## What it does

`wws05` works out the light that falls on some 560 moving objects a frame. 044B0 looks for the four nearest points in a tree (a heap: the children of i are 2i and 2i + 1; 96 bytes a point), weights them by 1 / (distance - inner radius), blends
their nine coefficients for each colour and turns them with the object. 04C98 makes a picture of 8 x 8 texels of them: 64 directions with nine factors each. With the switch both are done in C++ ([[native-functions]]).

## Invariants

- The terms are added in the order 1, 0, 2 to 8, as the program does: the result is then the same to the last bit in most cases.
- The original also writes 1 KB behind the picture (floats before packing). It is scratch: written anew in each call, nobody else reads it.

## Interactions

- None known.

## Evidence

[Data](../../docs/data/particles-half-2026-12-25.txt). 49,000 calls compared at the second level: none wrong; 11 pictures with a texel off by one, coefficients within 1e-5. wws05 2.72 to 1.47 ms of worker time a frame, all SPU work 28.1 to
27.2. No change in frame times on this PC.

## History and pitfalls

- 2026-12-25: built. I had first taken wws05 for a particle program; it is not.
