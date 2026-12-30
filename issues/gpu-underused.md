---
id: gpu-underused
kind: issue
title: "The card is busy but under-used: 98 % usage at as little as 350 W"
state: open
priority: medium
opened: 2026-12-30
updated: 2026-12-30
cards: []
issues:
  - "[[gpu-starved]]"
  - "[[graphics-beyond-the-console]]"
docs: []
---
## Now (2026-12-30)

**Noted only, nothing to do yet.** The user, 2026-12-30: "with the new shadow/quality changes in the last update, GPU load has increased. I believe this is to be expected, and I do have shadows turned up a bit (You also mentioned MSAA being 4x, but my desktop has always used 4x). That being said, we have a lot of GPU usage that's not "real". at 98% usage, the GPU reads as little as 350W, so it's busy, but under-utilized. Don't take any action now, but note it in the work queue."

The user's settings on the desktop: 3840x2160, MSAA 4 (always), shadow distance 200, detail 250 %. The card: an RTX 4090, 450 W.

## Known

- Session of 2026-12-30 (`data/mouse-window-2026-12-29.txt`, VRR 237): the card took 3.1 to 4.2 ms a frame, of the 4.22 that 237 a second leave. The log of the same session: 1,700 to 4,100 draws, 43 to 100 passes and 18 to 43 batches a frame.
- 98 % usage says that something was running all the time, not how much of the card it filled. Which part of a frame leaves it empty is not measured. [[gpu-starved]] was about a card that stood idle; this is another matter.

## To do, when it is its turn

1. Watts, clock and usage with the shadow settings of before and now, at one spot, so that the share of the new shadows is known.
2. Which passes leave the card empty: Nsight Graphics GPU Trace at that spot (skill gpu-profiling), unit by unit. Only then what to change.

## Timeline

- 2026-12-30: opened.
