---
id: memory-ahead
title: "KZ_MEMORY_AHEAD: the next block of the card's memory is asked for in good time"
digest: "A thread asks for the next 64 MB block of a kind once less than half a block of it is free. On the Deck one takes 7 to 10 ms: never in the middle of a frame."
chapter: renderer
plain: "Whenever something new came into view, the port asked the driver for more memory in the middle of a frame, which takes the Steam Deck half a frame. Now it asks before it needs it."
gain: "Steam Deck: the missed refresh at every new 64 MB of textures is gone (7 to 10 ms each)"
area: renderer
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/gpu/vk.cpp
symbols:
  - mem_take
settings:
  - KZ_MEMORY_AHEAD
tests: []
docs: []
issues:
  - "[[deck-pacing]]"
depends_on: []
related:
  - "[[vertex-vram]]"
  - "[[small-textures]]"
checked: 2026-12-29
---
## What it does

`mem_take` gives out pieces of 64 MB blocks, one list for each kind of memory (type; images apart). As soon as less than 32 MB of a kind are free, a thread of its own asks the driver for the next block. Whoever needs one that is on its way waits for that one instead of asking for a second.

## Invariants

- If the driver has none left, nobody asks ahead for that kind again; the draw that needs one asks as before (and stops the program if there is none, as upstream's does).
- Only ordinary blocks (pieces under 64 MB). Big buffers get blocks of their own, at the start.

## Interactions

- Costs up to one block of 64 MB for each kind in use. Upstream's budget for kept textures does not know of it.

## Evidence

- How it was found (2026-12-29): the canisters' route on the Deck missed a refresh at second 3.7 in nine runs of eleven; the log had "64 MB more of the card's memory (type 0, images), 7.71 ms" there. In the user's sessions one every few minutes.
- With it (mm-1, mm-perf, mm-2, e00b992): none there in three of three; the blocks come "ahead of time" in 8.5 to 10.7 ms. On this PC a block takes 0.2 to 0.9 ms: no difference to be expected.
- Not changed: the first block of a kind (type 0 for buffers, 8.5 ms) is still asked for when it is needed, while the level loads.

## History and pitfalls

- 2026-12-29: the user: "The remaining long frames I saw during level traversal looks like asset streaming delay?" It was not the reading or copying of the textures but the memory for them.
