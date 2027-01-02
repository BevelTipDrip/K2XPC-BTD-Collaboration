---
id: draw-unchanged
title: "KZ_DRAW_SAME: a draw works out again only what has changed since the one before"
digest: "A register newly read by targets(), region() or the fixed state needs its part in part_of. A program's constants may change between two draws: compare them."
chapter: often
plain: "Each of some 3,500 draws a frame worked out its targets, its state and its textures from scratch, though they are mostly those of the draw before. Now what has not changed is used again."
gain: "0.2 to 0.7 of 3.7 to 4.2 ms of the drawing thread at the bridge; 1 % / 0.1 % low on the screen 182 / 161 and 203 / 179 to 212 / 188 and 237 / 198"
area: renderer
status: active
default: on
origin: ours
upstream: no
files:
  - runtime/src/gpu/state.cpp
  - runtime/src/gpu/pipeline.cpp
  - tests/rsx/test.cpp
symbols:
  - put_reg
  - part_of
  - draw_now
  - fprog_get
  - same_wrong
settings:
  - KZ_DRAW_SAME
tests:
  - tests/rsx (scenes; KZ_DRAW_SAME=1 and 2)
docs:
  - data/bridge-2026-12-31.txt
  - study-medievil-performance.md
issues:
  - "[[drawing-thread]]"
depends_on: []
related:
  - "[[queue-stages]]"
  - "[[probe-homes]]"
  - "[[index-keep]]"
checked: 2026-12-31
---
## What it does

The user, 2026-12-31: "Yes, let's do that, everything on the list is a good candidate." After MediEvil's memory for the render state and Cemu's draw passes ([[drawing-thread]]).

A register that gets another value marks the part of a draw it belongs to (`part_of`: targets, fixed state, textures). At a draw the marks become counts (`changes`), and each part keeps what it came to last:

| Part | Used again while | At the bridge |
|---|---|---|
| colour masks, targets, clip rectangle | no register of theirs changed, same surfaces (`surface_epoch`), all of them in the RSX's own memory | 96 % of the draws |
| fixed state and its half of the pipeline's key | the same, no register of the state changed, same pass, same kind of primitive | 91 % |
| textures and their set | same program, only ordinary textures, nothing that `still()` would look at has moved, same batch | 39 % |
| fragment program's constants | same textures, up to four constants, compared where the program lies, same batch | 39 % |
| the program's place in the table | same address as before | |

`1`: on. `2`: both ways, every difference logged and counted (`stat_same_wrong`; the renderer tests then fail). `3`: by turns of two seconds, on in the odd ones.

## Invariants

- Every write to `reg` of kind STATE goes through `put_reg`, or sets `touched = 7` (the end of a frame set aside swaps all registers).
- Registers of no part are read at every draw: the mesh, the programs' places, TEXCOORD_CONTROL and ALPHA_REF (they change with nearly every program: with them in the state it stayed in 62 %, not 91). SHADER_CONTROL counts only with the bits the state reads.
- What is kept for a batch (set of textures, constants in the ring) is not used in the next one: room for vertices can begin a new batch in the middle of a draw.
- Programs of the sun and of lamps never keep constants: `fprog_constants` counts the sun's maps with them.
- A surface in main memory is never kept: its address comes from a table the game can change.

## Interactions

- [[probe-homes]]: a layer that changes hands raises `gen`; it is compared for each texture.
- [[queue-stages]]: the reader already leaves out writes that change nothing; without it (replays, tests) `put_reg` compares.

## Evidence

- **The game, version against version** (2026-12-31 13:45 to 13:55, the held view at the bridge, 48 s each, in the order old, new, new, old, [data](../../docs/data/bridge-2026-12-31.txt)): on the screen 1 % / 0.1 % low 181.9 / 160.7 and 202.5 / 179.4 without, 212.0 / 188.3 and 236.7 / 198.2 with it; frames over 5 ms 603 and 100, 39 and 15 of some 11,300. The drawing thread 1.16 and 1.06 us a draw without, 0.99 and 0.98 with it. As the game makes them, before the line of finished frames, no gain (1 % low 158, 144 and 154, 145).
- By turns of two seconds in one run (ds-t) it looks larger, 4.04 to 3.41 ms: off, this version still stores what each draw came to. Do not judge it by `3`.
- **Both ways in the game** (ds-c, `2`, the whole way to the bridge): 0 differences; targets kept in 97 % of the draws, state 93, textures 57, constants 56.
- Four captures: 0 differences; 30 pictures with and without it the same to the pixel. Replay, us a draw: 2.50 to 2.36 to 2.50 (uneven from start to start).
- tests/rsx scenes in eight variants with it (1 and 2, KZ_NO_EDS, KZ_D32, KZ_PROGRAM_TABLE=8, KZ_SETS_SPREAD=64, kept vertices and lists, KZ_NO_CONDITIONAL): 762 checks, 0 failures, 0 validation errors.

## History and pitfalls

- 2027-01-02: in the public release 0.2.0. "This PC only" and "not pushed" below were true on their day.
- 2026-12-31: built with the user's go in the test version (feature/draw-unchanged c3948ce, on top of release/btd-0.1 d62aea1; this PC only; package play-names, `k2xplay.py --test`), on by default there.
- First the constants were kept by a mark ("nothing has been written to the program's page and no new commands came"). The renderer's own check "the engine overwrites inline constants between draws" failed; no capture showed it. Now they are compared.
- 57 % of the draws change only mesh and constants, yet textures stay in 39 %: the others read pictures that are drawn (the light pass), which are not kept.
- Not in it: the vertices' formats and the vertex constants (every draw has new ones in the same block).
