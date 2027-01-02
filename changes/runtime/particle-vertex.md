---
id: particle-vertex
title: "KZ_PARTICLE_VERTEX=1: the vertices of the particles (wws01, function 050F8), made natively"
digest: "One vertex a call, exact but for the colour's last bit (1 in 140,000). Reads fixed places of the local store: only while wws01 sits at its link base 4000."
chapter: native
plain: "The function that lights and packs each corner of each particle, written in C++."
gain: "when it was built: 26 → 17 us a job, 1 % low at the screen 186 → 199 fps, before the limiter unchanged; now only for jobs that vertices-native gives back"
area: runtime
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/vertex.cpp
symbols:
  - vertex
settings:
  - KZ_PARTICLE_VERTEX
tests: []
docs:
  - data/particles-2026-12-25.txt
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[gpu-starved]]"
depends_on: []
related:
  - "[[skin-native]]"
  - "[[visible-native]]"
  - "[[spu-clear]]"
  - "[[vertices-native]]"
checked: 2027-01-02
---
## What it does

**[[vertices-native]] does this work now, as a whole native job**, and [[particle-groups]] makes the vertices inside the update. This function runs only in jobs of wws01 that are given back (a lamp dimmed by a grid, for one). So `KZ_PARTICLE_VERTEX=0` alone compares nothing.

wws01 builds the vertices of the particles, some 17,000 a frame in the second level. For each it calls 050F8, which lights it, packs what the format asks for and copies it into one of two buffers of 16 KB; a full one goes to memory. With the
copying function that was 45 % of the program. `vertex.cpp` does the same, through [[native-functions]]; `KZ_NATIVE_CHECK=n` compares.

- **Format** (third word at r3): position always; 200 a direction and 20 the normal, 11/11/10 bits; 10 the colour, 4 bytes; 400 four bytes as they are; 7 = 1 the place in the texture, 2 bytes. In this order.
- **Light** (byte at 1B26C): nine coefficients at 1BA00 with the normal turned by 8800; more from above (1B288); the lamp 8890 with a half-turned cosine towards 1BB60, dimmed by a grid of 8 x 8 x 8 (19B00, kind 2 at 1B270) or by the place in
  its box (kind 1); then its saturation (1B284).
- The program squares, takes a root, and so gets the product of light and colour: here it is the product.

## Invariants

- The addresses are those of the program at its link base; 050F8 itself has one of them built in (1FB80), so it cannot sit elsewhere either.
- The output buffer's state at 27B80 (which, how full, where to, the tags) stays the program's own: its last flush reads it.
- The thread's MXCSR (truncate, flush to 0) and fused multiply-adds as in the program: then the bytes are the same.

## Interactions

- The function is put in place when the game code is loaded ([[native-functions]]); off, nothing of it is there.
- The buffer goes out through `spu_mfc_command`, so [[particles-before]] keeps what it overwrites.

## Evidence

[Data](../../docs/data/particles-2026-12-25.txt). Second level.

- **180 million vertices compared** with the program's own: none wrong, 1,245 with one byte one off.
- wws01 26.0 to 17.3 us a run, 14.6 with [[spu-clear]]; all SPU work 32.9 to 30.6 worker-ms a frame.
- Still view, at the monitor's side of the limiter: 1 % low 184 and 187 to 195 and 203 fps, frame to frame p99 1.38 to 1.10 and 0.94 ms. **Raw lows and the swinging view: no change beyond the noise.** Six cores: raw 1 % low 115 to 121 fps.

## History and pitfalls

- 2026-12-25: the user: "It might be worth looking into the possibility of re-writing that function ourselves to get rid of the SPU translation overhead, as has been done before." Equal at the first run: the constants were read from the
  program's image and each branch followed on paper first.
- **Left:** the loop around it (05A90, 2,167 instructions, some 50 branches: how a particle is turned, texture animation, trails), at most 1.3 worker-ms. wws02 has no such spot: 65 functions and a third of it transfers.
