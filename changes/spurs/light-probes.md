---
id: light-probes
title: "KZ_LIGHT_PROBES=1: the light on moving objects (wws05), natively"
digest: "Two functions, 044B0 and 04C98: 1.0 us a call, not 4.2, exact but for the last bit. Keep the order of the nine terms. The points may lie in main memory."
chapter: native
plain: "The light that falls on moving objects, written in C++. The first function made with the framework from the start."
gain: "when it was built: 2.7 → 1.5 ms of worker time a frame, frames unchanged; now only for jobs that probes-native gives back"
area: spurs
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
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
  - "[[probes-native]]"
checked: 2027-01-02
---
## What it does

**[[probes-native]] does this work now, as a whole native job** or inside the draw lists, and [[particle-groups]] for the particles. These two functions run only in jobs of wws05 that are given back. So `KZ_LIGHT_PROBES=0` alone compares nothing.

`wws05` works out the light that falls on some 560 moving objects a frame. 044B0 looks for the four nearest points in a tree (a heap: the children of i are 2i and 2i + 1; 96 bytes a point), weights them by 1 / (distance - inner radius), blends
their nine coefficients for each colour and turns them with the object. 04C98 makes a picture of 8 x 8 texels of them: 64 directions with nine factors each. With the switch both are done in C++ ([[native-functions]]).

## Invariants

- The terms are added in the order 1, 0, 2 to 8, as the program does: the result is then the same to the last bit in most cases.
- On 1.1.1 the job manager leaves the points (some 200 KB) in main memory (`KZ_LOADS`, `spu_probes_in_place`): `points_of` finds them there. Read from the local store they are what lay there before.
- The original also writes 1 KB behind the picture (floats before packing). It is scratch: written anew in each call, nobody else reads it.

## Interactions

- Upstream's own search for the nearest (04178, `KZ_NATIVE` "probes") stays in place for other callers and is what leaves the points in main memory; both of ours do their own.

## Evidence

[Data](../../docs/data/particles-half-2026-12-25.txt). 49,000 calls compared at the second level: none wrong; 11 pictures with a texel off by one, coefficients within 1e-5. wws05 2.72 to 1.47 ms of worker time a frame, all SPU work 28.1 to
27.2. No change in frame times on this PC.

## History and pitfalls

- 2026-12-27, merge with 1.1.1: with both sides' light probes on, ours searched the local store for points that were not there. "pretty erratic rainbow flashing all over the weapons/environment" (the user, watching a test run). Frame times had shown
  nothing. Mended (78e39f7): pictures of one view changed colour in 5 to 8 % of their area from second to second, now under 1 %, as before the merge ([data](../../docs/data/work-on-1.1.1-2026-12-27.txt), `tools/k2xflash.py`).
- 2026-12-25: built. I had first taken wws05 for a particle program; it is not.
