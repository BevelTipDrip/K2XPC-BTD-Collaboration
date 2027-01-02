---
id: skin-native
title: "KZ_SKIN=1: the engine's skinning (wws23) done by code of ours on the same worker, three times as fast"
digest: "Since skin-groups KZ_SKIN=0/1 no longer decides: the whole job is native. mesh_run and Bones are shared with it. Exact within one step of rounding."
chapter: native
plain: "Skinning (bones moving the characters' vertices), written in C++ inside the old program. A whole job of our own does it now (skin-groups), and the graphics card makes the vertices (skin-card)."
gain: "it worked: 5.7 → 1.8 ms of worker time a frame, frames evener, not shorter; replaced"
area: spurs
status: superseded
default: off
superseded_by: "[[skin-groups]]"
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/skin.cpp
  - runtime/src/skin.h
  - runtime/src/spurs.cpp
  - runtime/src/spurs.h
symbols:
  - SkinJob
settings:
  - KZ_SKIN
  - KZ_SKIN_CHECK
tests: []
docs:
  - data/skinning-2026-12-24.txt
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[main-thread-waits]]"
depends_on: []
related:
  - "[[particle-feeders]]"
  - "[[particles-before]]"
checked: 2027-01-02
---
## What it does

**[[skin-groups]] does this work now, as a whole native job** (with [[skin-card]] the card makes the vertices). `SkinJob` is built only while `KZ_SKIN_GROUPS` is 0 or `KZ_SKIN_CHECK` is 1, so `KZ_SKIN=0` alone compares nothing, though `KZ_SKIN=1` still stands in the table.
What is left of it in every frame is the arithmetic (`bones_of`, `mesh_run`: faces, and everything without skin-card). What follows is how it was.

wws23 (Anim.Skinning) places the vertices of everything that moves with bones: 80,000 to 120,000 a frame. With `KZ_SKIN=1` the job's own program still asks the job manager for its room and reports its end; at its last call before the
work (+0x44 of the job's context) `SkinJob::work` does the work with the data that is in the local store, writes the vertices straight to main memory, and leaves the program with no bones and no meshes.

In: a mesh has a scale and an offset for positions of three 16-bit numbers, two weights (the third is what is missing to 1), a normal in three bytes, three bone numbers: 14 bytes; with two more directions 20. Faces first get lists of
moves, one for every 256 vertices. Out: 32 bytes: position, the way moved since the frame before (for motion blur), normal, the two directions packed into 11, 11 and 10 bits.

`KZ_SKIN_CHECK=1` with it: the program does the work as well, and what it wrote is compared with ours.

## Invariants

- The bone and mesh counts are changed in the program's own copy (stack +80) and in room 1, never in the job's parameters: those become the next job's ([[ray-split]]).
- A job that looks different (type over 1, over 64 meshes, 256 bones, 64 lists of moves) is left to its program and logged; ten lines at most.
- No other SPU program reads the output within 5 ms: byte by byte in both views. The main thread was not looked at.

## Interactions

- With [[skin-groups]] the job is whole and native, and what is here (`SkinJob`) is not used.
- Any upstream change to how a job is entered (`offset == 0x30`) or to spu_extern_branch switches it off without a word: look for the log line `KZ_SKIN=1`.

## Evidence

[Data](../../docs/data/skinning-2026-12-24.txt). Common switches as in [[frames-ahead]]'s runs; before the limiter.

- **Same result:** 527 million vertices compared in the game (1.1 million meshes, 3,165 with moves, 936,000 with two directions): position at most 0.000029 off, everything else at most 1 step.
- **Worker time of wws23:** 5.71 to 1.82 ms a frame (smoky), 4.22 to 1.26 (light); all SPU work 36.3 to 31.3 and 31.7 to 26.3.
- **Frames**, two pairs (12 and 35 s a view, the second in reverse order): smoky middle frame 5.28 to 5.40 and 5.23 to 5.33 ms, 1 % low 143 to 141 and 151 to 148 fps; frame to frame p99 2.42 to 2.09 and 2.20 to 1.69 ms. Light 1 % low
  205 to 213 and 212 to 214 fps, frame to frame 1.32 to 0.93 and 0.81 to 0.64.
- SPURS suite with it off and on: 6.9 million checks each, 0 failed. It does not run wws23.

## History and pitfalls

- 2026-12-24: made as the reference for skinning on the card, and that was not built: this shows that a frame gets no shorter when the workers have less to do. A processor with fewer cores may gain [not tested].
- On in the versions the user has played since 2026-12-26; not looked at by itself.
- 2026-12-24: at the end of the series for upstream the 1 % low is better in every run with it (two each): eight cores 171 to 175 fps (smoky), 213 to 216 (light); six cores 143 to 147 and 163 to 181
  ([data](../../docs/data/series-1.1.0-2026-12-24.txt)). In the middle of the series the average drops a little.
