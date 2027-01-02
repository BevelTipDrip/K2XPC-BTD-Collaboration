---
id: skin-card
title: "KZ_SKIN_CARD: the graphics card works out the engine's skinned vertices"
digest: "A draw means a skinned mesh only if it begins where the mesh does and the 16-byte mark is untouched: that memory is used again for other vertices all the time."
chapter: ahead
plain: "Figures that move with bones were worked out by the processor, written to memory and copied to the graphics card. Now the card does it itself, right before it draws them."
gain: "PC, at the bridge: 1 % / 0.1 % low 177 / 157 → 198 / 177, the drawing thread 4.22 → 3.73 ms a frame, 8.1 → 0.8 MB of vertices copied"
area: renderer
status: active
default: on
origin: ours
upstream: no
files:
  - runtime/src/skin_card.h
  - runtime/src/skin.cpp
  - runtime/src/gpu/skinning.cpp
  - runtime/src/gpu/skinning.h
  - runtime/src/gpu/glsl/skin.comp
  - runtime/src/gpu/state.cpp
  - runtime/src/gpu/vk.cpp
symbols:
  - skin_card
  - skin_find
  - skin_place
  - skin_record
  - skin_plain
  - SkinJob
settings:
  - KZ_SKIN_CARD
tests:
  - tests/rsx (scene "skinned by the card"; KZ_SKIN_CARD=1)
docs:
  - data/skin-card-2026-12-31.txt
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[drawing-thread]]"
  - "[[deck-battle]]"
depends_on:
  - "[[skin-groups]]"
related:
  - "[[vertex-keep]]"
  - "[[vertex-vram]]"
  - "[[skin-native]]"
checked: 2027-01-02
---
## What it does

The user, 2026-12-31: "yes, build skinning on the GPU next, and we can attack the buffer later."

The job (wws23, [[skin-native]]) works out its bones' matrices as before (now and one frame ago), puts them as rows into a ring of 48 MB, and hands over each mesh: source, destination, scale, offset, count, form. It writes no
vertices, only a mark of 16 bytes where the mesh would begin: a constant, the mesh's number, and both turned round. The renderer's thread looks at the beginning of each block of vertices of 32 bytes; finds it a mark, the card makes
the mesh into the vertex ring at the start of the batch (`skin.comp`, one dispatch a mesh, two barriers a batch), and the draw reads it there. The vertex programs do not change: the card writes what the program would have written, high bytes first.

Each batch that draws a mesh makes it again (1.9 times a frame on the average), so nothing has to outlive a batch, and a mesh that the engine draws again without a new job is made from the same matrices.

`1`: on. `2`: the job writes the vertices too, and every 61st mesh is read back and compared (slow). `3`: by turns of two seconds, the card in the odd ones.

## Invariants

- The mark is the only thing that tells. 4 % of the draws with vertices of 32 bytes hit an old mesh's place with other data in it; none of them begins at the mesh's beginning with the mark intact (measured with contents, sk-b).
- The job says that it is done only after the mark is written and the mesh handed over.
- A mesh is found by its number: the last 16,000 meshes and 48 MB of matrices, some 45 frames. Older: the draw is left out and counted in the log (never seen).
- While a recording is made (F9), the vertices are worked out on the processor and written to memory: a recording holds memory.
- Without vertices in video memory (Linux) the batch's copy of the vertex ring leaves out the places where the card writes.

## Interactions

- Meshes with moves (faces) stay on the processor and write over the mark.
- The source stays in the vertex memory by [[vertex-keep]]; without it a copy goes along.

## Evidence

[Data](../../docs/data/skin-card-2026-12-31.txt).

- **By turns in one run** at the bridge: on the screen 1 % / 0.1 % low 176.6 / 156.7 by the processor, 198.0 / 176.6 by the card; the drawing thread 4.22 and 3.73 ms; the card's own time as before (3.14, 3.10).
- **The same as the processor's:** 10 million vertices in the game, place at most 0.000002 off, all else at most one step.
- **Nobody else reads them:** 14.8 million pages closed on the way to the bridge and in a cut scene, two reads, both by our own drawing thread.
- **Steam Deck**, with [[mix-native]], [[mp3-native]], [[decals-native]], off and on (one pair a scene, in ms: to be confirmed in cycles): all SPU programs 23.6 to 15.3 ms a frame (second level) and 20.3 to 14.7 (an explosion), skinning alone 5.23 to 0.73; processor threads busy 3.77 to 3.21 of 8;
  the graphics chip 9.71 and 9.70 ms.
- tests/rsx: a scene of its own, 20 checks (kept, across pages, copied sources; a new job, other vertices in its place; 4,000 vertices against the processor's), 782 in all, 0 failures, 0 validation errors, with and without vertices in video memory.

## History and pitfalls

- 2026-12-31: built with the user's go: `feature/skin-card` (on [[draw-unchanged]]), in `setup/skin-and-sound-2026-12-31` f1a0afb on by default; the PC's test version. This PC only.
- First the renderer kept a table of all meshes by address: 78,000 after two minutes, the kind of table that stops the game when it grows ([[program-table]]). The number in the mark made it needless.
- Reading everything back for the comparison made 10 frames a second: video memory is slow to read. Every 61st mesh is enough.
