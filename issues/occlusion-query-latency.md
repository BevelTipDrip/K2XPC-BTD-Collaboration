---
id: occlusion-query-latency
kind: issue
title: "The engine waits for occlusion results (pixel counts) from the GPU: hide the latency, or replace the queries"
state: open
opened: 2026-12-22
updated: 2026-12-22
cards: []
docs:
  - study-medievil-performance.md
issues:
  - "[[gpu-half-busy-uneven-frames]]"
---
## Now (2026-12-23)

**Looked at again, no gain** (light runs of 02:35, [data](../docs/data/light-2026-12-23.txt)): with `KZ_OCCLUSION=2` no wait for a count is left,
and the spikes every 66.7 ms are as high as before (1.4 to 2.0 ms). They are the game's logic tick; the wait only shows where its delay
ends up. No visual fault was reported.

**Why it was looked at again** (run of 02:08, [data](../docs/data/fight-2026-12-23.txt)): every 66.7 ms a frame is about 2 ms longer,
and in 64 % of these the main thread waits for a pixel count (p50 0.35 to 0.45 ms, up to 3), which it hardly does in others. The level
2 runs below were at the smoky spot, where the ray casts hid this. Next: `KZ_OCCLUSION=2` against without, in one light view.

**Measured** (one run each, [data](../docs/data/occ-2026-12-23.txt)): nothing waits for a count at level 2 (20 labels a frame
stored at once, no waits of the main thread), yet the long frames still wait for the same thing, the ray casts
([gpu-half-busy-uneven-frames](gpu-half-busy-uneven-frames.md)). 1 % lows 92.7 / 94.4 / 102.9 fps at level 0 / 1 / 2, 0.1 %
82.4 / 81.7 / 92.0; at 1,500 to 1,700 draws p99 10.63 / 10.21 / 9.66 ms. But a run without the switch two hours before
(`wake-off`) had 101.8 and 88.8: **a gain from level 2 is possible, not shown**. The card's working time is the same (3.5 ms).
At this view the card stops 1.2 to 1.5 times a frame for a light, not 8. So neither HZB nor older counts is urgent here;
a spot with more lights may differ.

### Before (2026-12-22)

**Read in the code** (2026-12-22, `runtime/src/gpu/state.cpp`, `report_wait`): when the engine's main thread is about to
read a pixel count (an RSX report: an occlusion query result), it spins until the GPU's result has been delivered
(`deliver`). A CPU-on-GPU wait across the PCIe bus; until 2026-12-22 no counter saw it (only `KZ_TIMELINE`). How often
and how long in play: not measured yet; `KZ_TRANSFERS` counts it per frame (`report_waits`, `report_wait_ms`; card
[frame-transfers](../changes/tooling/frame-transfers.md)).

**The user, 2026-12-22**, from MediEvil: "MediEvil had the same problem. The cheap hack was to just mark everything as
"seen", but that causes over-drawing. The real solution was to switch to HZBOcclusion, and then let the CPU use old data
(2-3 frames behind). We can probably do something similar here: either implement our own HZBOcclusion, or hide the
latency of the PCI-E bus by using older data. This is a common fix for discrete memory pools."

So, candidates, none chosen yet:
1. **Older results**: hand the engine the pixel count of a query from 2-3 frames back instead of waiting for this one.
   Has to keep what the engine does with a count faithful enough (what it decides from it: draw or skip an object).
2. **Our own hierarchical-Z occlusion** (as UE4's HZB in MediEvil): test bounds against a depth pyramid on the GPU and
   answer from that.
3. Not: answering "visible" to everything (MediEvil's first hack: overdraw).

Before choosing: the profiling run (how much of the slow frames is `report_wait`), what the engine uses its reports for
(Killzone 2's own code: which draws are conditional, how many queries a frame), and MediEvil's notes on how its fix was
made and measured: [study-medievil-performance](../docs/study-medievil-performance.md#occlusion-from-everything-visible-to-hzb-with-results-3-4-frames-old)
(MediEvil's own path: real queries 2-3 frames old were dropped, as the game's wait still cost more; UE4's HZB served
from the newest finished readback, remapped by object key, not slot, won; stale results under the wrong keys culled
the player and the ground).

## Ruled out

- Marking every query as seen (the user, from MediEvil: it causes overdraw).

## Evidence

- `state.cpp`: `report_wait` (spin until `report_pending` is 0), `deliver` (stores the pixel count when the batch with the
  query has finished).

## Timeline

- 2026-12-22: opened from the user's note on MediEvil's occlusion fixes.
- 2026-12-22 23:45: 101 counts a frame read back; conditional drawing stops the card about 8 times a frame until a count
  is there (gpu-half-busy-uneven-frames). Cost not measured.
- 2026-12-23: the user: occlusion before uploads. Built: `KZ_OCCLUSION` 1 and 2 ([occlusion-old-counts](../changes/renderer/occlusion-old-counts.md)),
  not run yet. The run with stacks (00:21) ended before the main thread's samples were written: to be repeated.
