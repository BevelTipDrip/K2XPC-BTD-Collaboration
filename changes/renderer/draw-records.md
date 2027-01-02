---
id: draw-records
title: "KZ_DRAW_RECORDS: a draw's constants are found by a number that comes with it (1), equal draws in a row are one call (2), depth-only ones are sorted first (3)"
digest: "The number (gl_BaseVertex) counts 16 bytes, Mesa aligns blocks to 4: keep the 16, or the picture breaks on AMD only. Compare pictures on the Deck, not here."
chapter: renderer
plain: "For every draw the recorder told the driver anew where that draw's numbers lie. Now they are one big table, and the draw brings its place in it. Draws that differ in nothing else, as most of those into the shadow maps, go to the driver as one."
gain: "Steam Deck: 65 % fewer calls; recorder 1.28 → 1.16 us a draw in a replay, by turns; in the game 1.01 → 0.88 (one pair, to be confirmed). PC none"
area: renderer
status: active
default: mixed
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
  - sort_draws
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

3. Draws in a row that write only depth (no colour, no stencil, LESS or LESS OR EQUAL) leave the same map in any order, so they are sorted by pipeline and textures first (`any_order`, `sort_draws`).

The idea is RPCS3's (pull request 17427: 10 to 20 %, most on Mesa) and MediEvil's "run replay", see [[drawing-thread]].

## Invariants

- A block begins at a multiple of 16 bytes in the ring.
- A draw without indices: `firstVertex` is the number, `firstInstance` its first vertex. There is never more than one instance.
- What may have bound its own sets (`Cmd::FN`) resets `fs`, too: with this on, only that one leads to a new bind.
- A row ends at anything in the list that is not a draw (passes, pixel counts, uploads).

## Interactions

- Default: 3 on Linux, off on Windows (defaults.cpp).
- Without [[draw-unchanged]] hardly two draws in a row share their fragment constants.
- `KZ_RECORD_CLOCK=1`: what the draws cost the recorder, us each, with or without this.
- Without `shaderDrawParameters`, or with storage buffers under 192 MB, it stays as before; the log says so.

## Evidence

[Data](../../docs/data/cheaper-work-2026-12-31.txt), 3: the same pictures to the last bit, no Vulkan errors, 46 % fewer calls. On NVIDIA's driver no gain. In the game: second level, some seconds, picture right. Renderer tests with 1, 2 and 3: 0 failures. On the Steam Deck (4a, 4b): the same pictures to the last bit; recorder 1.28 to 1.16 us a draw in the replay, 1.01 to 0.88 in the game. Less than hoped for: what costs Mesa is the change of pipeline, 44 of 100 draws, and in the scene those are really other programs.

## History and pitfalls

- 2026-12-31: built after the user's "I also think the native job manager and cheaper drawing are worth it".
- On the Deck the first version drew a wrong picture, which looked like a gain of a third on the graphics chip. The alignment; see the digest.
- Not done: to sort the scene's own draws by pipeline, too. It would save most of 1,100 changes a frame (some 1 ms, estimated), but where two surfaces are equally near, another one would win, and the engine's order from near to far is lost.
- At first nothing was merged: every draw had a copy of its fragment constants of its own.
