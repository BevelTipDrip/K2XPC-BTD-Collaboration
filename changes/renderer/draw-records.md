---
id: draw-records
title: "KZ_DRAW_RECORDS: a draw's vertex constants are found by a number that comes with it (1), and equal draws in a row are one call (2)"
digest: "The number is gl_BaseVertex, in vec4s from the ring's start; a draw without indices gives its first vertex as the first instance. No gain on NVIDIA; for Mesa."
chapter: renderer
plain: "For every draw the recorder told the driver anew where that draw's numbers lie. Now they are one big table, and the draw brings its place in it. Draws that differ in nothing else, as most of those into the shadow maps, go to the driver as one."
gain: "none on the PC (0.28 → 0.27 us a draw); the Steam Deck is not measured yet"
area: renderer
status: active
default: off
origin: ours
upstream: no
files:
  - runtime/src/gpu/vk.cpp
  - runtime/src/gpu/vk.h
  - runtime/src/gpu/shader_vp.cpp
  - runtime/src/gpu/shader.h
  - runtime/src/gpu/state.cpp
symbols:
  - record_draws
  - B_RECORDS
  - block_f
  - multi_most
settings:
  - KZ_DRAW_RECORDS
  - KZ_RECORD_CLOCK
tests:
  - tests/rsx (scenes; KZ_DRAW_RECORDS=1 and 2)
docs:
  - data/cheaper-work-2026-12-31.txt
  - study-medievil-performance.md
issues:
  - "[[drawing-thread]]"
  - "[[deck-battle]]"
depends_on: []
related:
  - "[[draw-unchanged]]"
checked: 2026-12-31
---
## What it does

Each draw has a block in the ring: clip scale and offset, where its vertices lie, its vertex constants. Until now that was a uniform buffer bound again for each draw with another offset.

1. The ring is bound once as a storage buffer, and the vertex program reads its block at `gl_BaseVertex`, which comes with the draw as the offset of its vertices. The real index is `gl_VertexIndex - gl_BaseVertex + gl_BaseInstance`.
2. Draws in a row with the same pipeline, textures, fragment constants, state and kind of index go as one `vkCmdDrawMultiIndexedEXT`. For that, fragment constants equal to those of the draw before stay one copy (state.cpp, `looks`).

The idea is RPCS3's (pull request 17427: 10 to 20 %, most on Mesa) and MediEvil's "run replay", see [[drawing-thread]].

## Invariants

- A block begins at a multiple of 16 bytes in the ring.
- A draw without indices: `firstVertex` is the number, `firstInstance` its first vertex. There is never more than one instance.
- What may have bound its own sets (`Cmd::FN`) resets `fs`, too: with this on, only that one leads to a new bind.
- A row ends at anything in the list that is not a draw (passes, pixel counts, uploads).

## Interactions

- Without [[draw-unchanged]] hardly two draws in a row share their fragment constants.
- `KZ_RECORD_CLOCK=1`: what the draws cost the recorder, us each, with or without this.
- Without `shaderDrawParameters`, or with storage buffers under 192 MB, it stays as before; the log says so.

## Evidence

[Data](../../docs/data/cheaper-work-2026-12-31.txt), 3: the same pictures to the last bit, no Vulkan errors, 46 % fewer calls. On NVIDIA's driver no gain. In the game: second level, some seconds, picture right. The Steam Deck, which it is for: not run yet.

## History and pitfalls

- 2026-12-31: built after the user's "I also think the native job manager and cheaper drawing are worth it".
- At first nothing was merged: every draw had a copy of its fragment constants of its own.
