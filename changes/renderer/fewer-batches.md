---
id: fewer-batches
title: "Fewer batches: a frame is no longer cut every 100 draws, and a pass says once what it waits for"
digest: "KZ_PIECE cut a frame every 100 draws for post effects that wait no more; each cut splits the open pass. Only with KZ_POST_AT_ONCE. On both systems."
chapter: renderer
plain: "The game's commands went to the graphics card in some thirty small parcels a frame, and at each border the card ran empty. Now they go in a few large ones, and the card has something to do all the time."
gain: "4K, MSAA 4x, heavy view, uncapped: 260 to 287 frames a second, 0.1 % low 242 to 255; the card draws 429 W instead of 395"
area: renderer
status: active
default: on
origin: ours
upstream: candidate
files:
  - runtime/src/gpu/state.cpp
  - runtime/src/gpu/pipeline.cpp
  - runtime/src/defaults.cpp
symbols:
  - render_pass
settings:
  - KZ_PIECE
  - KZ_PASS_ONCE
tests: []
docs:
  - data/gpu-drains-2026-12-30.txt
  - data/gpu-trace-2026-12-30.txt
issues:
  - "[[gpu-underused]]"
depends_on:
  - "[[post-at-once]]"
related:
  - "[[frames-ahead]]"
  - "[[hzb]]"
checked: 2026-12-30
---
## What it does

- `KZ_PIECE=draws` is upstream's (1.0, 100 unless set): the draw that fills a piece sends the batch. Our table sets 100000. What still sends one: 1,024 draws at the border of a pass, a label the game waits for once more than 256 draws are in, the picture itself, our depth picture ([[hzb]], so that it is back sooner), a wait.
- `KZ_PASS_ONCE=1`: a render pass has only the dependency in front of it. The one behind it said the same once more to the next pass.

## Invariants

- **`KZ_PIECE=0` does not switch it off: it sends a batch for every draw.** Off is 100, upstream's number.
- KZ_PIECE large only with KZ_POST_AT_ONCE=1: without it the engine's post effects wait for the first pictures of the frame.
- KZ_PASS_ONCE: whatever reads what a pass wrote, other than the next pass that writes it, needs a barrier of its own. `image_use` makes one for every change of a layout; with the same attachment layout it makes none and counts on the pass's own dependency in front, which stays.

## Interactions

- [[post-at-once]] has to be on. [[frames-ahead]]: the card has the frame before to work on while the next one is read, so it needs no early start.
- [[hzb]] still sends a batch of its own once a frame, so that its depth picture is back sooner. Nothing waits for it: that cut could go too, for a slightly older picture (the user, 2026-12-30).
- Where the card is not the limit it begins a frame later: at 60 and at 237 the picture was no older for it (within 1 ms).

## Evidence

- [Data](../../docs/data/gpu-drains-2026-12-30.txt): Nsight's GPU Trace, eight variants.
- PC without a profiler (4K, MSAA 4x), before and after, one run each: uncapped in the heavy view 257 to 283 a second, 0.1 % low 240 to 261, turning 182 to 211; at VRR 237 on the way to the burning building and firing there 219 to 237 (1 %) and 210 to 237 (0.1 %), the card busy 92 % and 86 %; at 60 as even as before, the picture as old (27.9 ms).
- Steam Deck at AUTO (one pair, to be confirmed), 87 s with the canisters' explosion: pictures off by over half a millisecond on the screen 136 before, 16 after; missed refreshes 5 and 1; 12 to 17 batches a frame, now 6.
- The renderer's suite with Vulkan's checker and its synchronisation checks, nine variants, with both switches on: no failure, no message.

## History and pitfalls

- 2026-12-30: found with Nsight, which the user asked for. The user, while the first traces ran: "I think our scheme that lets the CPU run slightly ahead removes the need for the batches, right?"
- The number of drains is no measure of lost time: with no dependency at all there were 130 instead of 250 and the frame took as long as before. Judge by the frame's time and by how empty the shader units are.
- The time stamps of a batch and its empty command buffer cost nothing worth having.
