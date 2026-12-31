---
id: deck-shared-memory
kind: issue
title: "Steam Deck: processor and graphics share one memory: what can we do there that a desktop PC cannot?"
state: open
priority: medium
opened: 2026-12-31
updated: 2026-12-31
cards: []
issues:
  - "[[drawing-thread]]"
  - "[[spu-work-on-the-gpu]]"
  - "[[deck-battle]]"
docs: []
---
## Now (2026-12-31)

To be looked into later, not begun. The user, 2026-12-31: "Readbacks/memory transfers on the deck are cheap, there may be ways to improve performance on the deck that can't work on a desktop PC. It's worth looking into later (just note in the queue we should research this)"

And on the same day: "The deck also has lots of room to spare on the GPU, it clocks itself down to 800mhz or less, so anything that can be moved off of the CPU to the GPU will likely increase performance."

**To find out first** (questions, no answers yet):
- Which of our copies are for nothing there: vertices, constants, index lists and textures that the graphics chip could read where the game or our SPU programs wrote them. Vulkan: `VK_EXT_external_memory_host` for the game's memory; whether RADV takes it, and what reading it costs the chip.
- Which results could come back from the chip within a frame, where a desktop card would cost 0.3 ms and more: visibility counts, depth for the culling, rays against the depth, particles.
- SPU work on the chip whose result the processor needs again. On the desktop only what is merely drawn can go there ([[spu-work-on-the-gpu]]).
- What it costs in power: chip and processor share 15 W, so work moved over is not free ([[deck-battle]]: the battle takes 13.7 W, the chip at 1,040 MHz and 80 % busy, not at rest).

## Ruled out

## Evidence

## Timeline

- 2026-12-31: opened on the user's idea.
