---
id: occlusion-query-latency
kind: issue
title: "The engine waits for occlusion results (pixel counts) from the GPU: hide the latency, or replace the queries"
state: done
opened: 2026-12-22
updated: 2027-01-02
cards:
  - "[[newest-count]]"
docs:
  - study-medievil-performance.md
issues:
  - "[[gpu-half-busy-uneven-frames]]"
---
## Now (2027-01-02): done

[[newest-count]] takes the wait away: the main thread takes the newest count that is there. It is on by itself in our builds and releases, and upstream has it since 1.1.3 (pull request 149, merged 2026-12-28).
The user on this and the script fix, 2026-12-27: "They looked correct to me" ([[giant-ticks]], Timeline). What came after it, the tick itself: [[giant-ticks]].

## Before (2026-12-27)

**It is a real wait, and it goes: 0.1 % low 129 to 171 and 120 to 155 fps** where the user found spikes ("it happens when shooting a machine gun at a building with enemies firing back at you, fire, etc."; "the disparity in framestimes is massive"). [Data](../docs/data/machine-gun-2026-12-27.txt).

- **What happens:** the engine updates its lights on the main thread (sub_4508A0, by 453510 and 27BE80) and reads for each the count of its visible pixels (indirect call at 52EB58, to `report_wait`). A count takes 2.9 ms from the question to the answer, 2.6 of them until the card begins with that batch.
  Usually that time has passed when the main thread asks. After a logic tick (2.3 ms, up to 6.8 there) the frame is handed over late, the main thread wants the count 0.6 ms after it was asked for, and stands still for 2.3 ms. So a tick is paid twice, 15 times a second.
- **The test:** `KZ_REPORT_OLD` (branch `test/capture`): the main thread takes what stands there, the count of two frames ago; the card's own conditional drawing and the labels stay as they are (`KZ_OCCLUSION=2` changes those too). On and off in turns of two seconds within one fight ([k2xturns.py](../tools/k2xturns.py)):
  1 % low 201 to 210 and 142 to 189, 0.1 % low 129 to 171 and 120 to 155, long frames a third. A run without the switch split the same way: 137 and 132, no difference.
- **With `KZ_FRAMES_AHEAD=2` there is little left of it** (0.1 % low 163 and 160, long frames 1.4 to 0.8 a second): being ahead hides the wait. So this gives most of that steadiness without its frame of delay.
- **Why it was dropped on 2026-12-23:** compared run against run, when the tick and other waits were longer. Two runs of one route differ by 50 to 453 long frames with the same settings, so such a comparison shows nothing.
- What a light shows for two frames too long or too short (8 ms at 237 fps, 67 ms at 30) nobody has looked at yet.

**The user, 2026-12-27, after playing with it:** "yes, that seems a lot better comapred to what it was previously". What is left there: [[giant-ticks]].

**Built: [[newest-count]]** (`feature/newest-count`, in the play build, not in `work` yet), on by itself, in the better form that the user asked for: the newest count that is there. 0.1 % low 129 to 174 and 123 to 151 fps. **Next:** the user looks at lights, flares and muzzle flashes; then `work`, and the question whether it goes into pull request 133. Then the tick itself: 2.3 ms in the middle, 6.8 at worst, in that place.

## Before (2026-12-23)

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
- 2027-01-02: closed, in a review of all notes.
