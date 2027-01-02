---
id: cpu-one-frame-ahead
kind: issue
title: "The main thread begins its next frame while the draw-list tasks of this one still run: main thread, tasks and card side by side"
state: parked
priority: medium
opened: 2026-12-23
updated: 2027-01-02
cards:
  - "[[particles-before]]"
  - "[[frames-ahead]]"
  - "[[lights-early]]"
  - "[[task-footprint]]"
  - "[[frame-ahead]]"
docs:
  - study-medievil-performance.md
issues:
  - "[[gpu-half-busy-uneven-frames]]"
  - "[[occlusion-query-latency]]"
---
## Now (2027-01-02): parked

It waits since 2026-12-24 for less SPU work. That has come: at the bridge on the Steam Deck 35.7 ms a frame in 0.1.1, 17.6 now ([data](../docs/data/bridge-main-thread-2027-01-01.txt), 10 and 17). Whether the overlap pays now was not measured.
What to know before taking it up again: it was built on [[particles-before]], which is off since 2027-01-01, and the last try ended in a crash (elf08 reads address 0).

## Before (2026-12-24, 00:50): a copy that works, and still little to win

The copy exists ([[particles-before]], branch `feature/particles-before`): what the next particle update writes is kept byte by byte, and lines that others change can be kept with it. With it the overlap ran about 1,900 frames
instead of 163. Measured in them: the main thread does 1.61 ms beside the lists and then **still waits 2.52 ms** for them (2.45 without the overlap); about 5.1 ms a frame, not 5.26. The 0.86 ms estimated below were
not there: the lists took longer. Why is not known: not the full cores, as first written here ([[main-thread-waits]], 01:20); perhaps that every transfer of theirs goes through the runtime.

**Waits for less SPU work** ([[spu-work-on-the-gpu]]). Then: learn the changing lines all the time (530 to 730 a frame, 1.2 of them new), and find what elf08 still reads that is gone (address 0).

## Before (2026-12-23, 23:45): what the copy could win, and what comes after

With [[frames-ahead]] the main thread does not wait for the card any more. Smoky view, run fc-2: a frame is 5.11 ms; in it the main thread waits 2.4 ms for the draw lists and about 1.0 for the particle update, and
**the command thread (the queue, one thread) is busy for 4.25 ms** (2.65 us a draw, 1,604 draws), the card 3.1. So:
- The draw lists beside the main thread's next frame, or the particles of the frame before: **at best 0.86 ms of the 5.11**; then the command thread sets the pace. In the light view there is nothing to win at 237 fps but time in hand.
- After that the command thread's own work.

What must be kept apart: [[frame-ahead]], the last entry. **Proposed:** when the main thread goes on, the lines known to change are copied, and the draw-list tasks read the copy (their transfers all go through the runtime). Which lines: learned
in the first frames, by comparing what the tasks have read before and after the main thread's part. What the game frees meanwhile is given back only when the tasks are done.

**Corrected 2026-12-23, 21:00:** "the main thread at work" below holds a wait that the recorder does not see (many sleeps of a few microseconds, for the particle update, over 1 ms in every frame): [[main-thread-waits]].

## Before (2026-12-23, night): step 1 built and run, nothing won; waits for less SPU work

**Measured** (card [[frame-ahead]], [data](../docs/data/ahead-2026-12-23.txt)): with the main thread running ahead and nothing protected, the middle frame at the smoky spot stayed the
same and the long frames got longer; then the game ended, as expected without a copy. So step 2 (the copy) was not built.

**Why:** two things that the estimate below left out.
1. **The SPU workers are full.** From 0.5 to 4.5 ms of a smoky frame of 6.8 ms, 8.5 to 11.5 of the 12 have a job, on 8 cores (16 threads): 49.3 worker-ms a frame, 35.4 in the light view.
2. **A second chain** beside the draw lists: particle update (0.5 to 2.5 ms) and its ray casts (1.6 to 5.0), which the main thread waits for (2770A0) before it may start the next draw lists.

| worker-ms a frame | smoky (6.8 ms) | light (4.4 ms) |
|---|---|---|
| **particles** (update wws02, ray casts wws04, wws01) | **26.2** | **17.2** |
| draw lists (elf13, 11, 07, 08, 09, 06, wws05) | 8.1 | 4.7 |
| skinning (wws23) | 6.3 | 4.6 |
| kd-tree (elf04) | 5.5 | 6.7 |
| the rest | 3.2 | 2.1 |

So the SPU work comes first: [[spu-work-on-the-gpu]]. Then this again.

**On the frame of latency, the user (2026-12-23):** "if this allows the game to hold higher .1% lows, it's worth it in every way. Even with a 237 FPS average, the unsteady frames and
.1% lows make it feel stuttery, juddery, and unpleasant. [...] +4ms of latency is more than worth the trade off. We'll look into latency improvements after performance is sorted out."

## Before step 1 (2026-12-23)

**The user:** "In Medievil, things are set up to let the CPU run ahead, to the GPU is always one frame behind and as long as they take the same amount of time to complete
their frame, neither waits for the other." "I am hoping we can make it so the GPU and CPU are not running in lockstep, that is probably the biggest potential win
here." "were still very far from the real architectural changes we need to get the performance improv this game should have."

**Now, one after the other** (`KZ_ASIDE=1,KZ_RAY_SPLIT=32,KZ_LIGHTS_EARLY=1`; medians, [data](../docs/data/ahead-2026-12-23.txt)):

| | smoky, ms | light, ms |
|---|---|---|
| frame | 6.22 | 4.21 (RTSS's limit) |
| the main thread at work (frame less its recorded waits) | 2.92 (p90 5.15) | 2.62 (p90 3.44) |
| the task chain, first start to last end (another run, jobs recorded) | 4.01 | 1.90 |
| the card | 3.10 | 2.80 |

Side by side, the longest of the three sets the frame: **at best about 4.0 ms at the smoky spot instead of 6.2, about 2.8 in the light view** (wrong, see above). An upper bound, inferred: the
p90 of the main thread (ticks) is above it, and more work at once makes each part slower.

**What stands in the way, measured** (`tools/k2xchanges.py`, one run, standing still): the chain works on the game's live data.
- It reads 2.27 MB from outside itself a frame (light view 1.41), at the same addresses each frame: one copy, no second buffer.
- **Of these, only 132 KB (2,119 lines of 64 bytes, 530 pages) changed at all in the smoky stretch, 57 KB in the light one.** So what has to be kept apart is small.
- The changes are spread: some in the first third of the chain (the main thread is not at the wait yet), some from the moment the wait ends. So the wait cannot just be
  moved to a later place; the chain needs its own copy of these lines.
- Turning, walking and loading change more: **not measured.**

**Read in the code:** sub_50580 waits for the group (sub_62720, 627CC), then for a label of the card's (sub_622C0, 48B18); its caller sub_6AEB18 then goes through the
views and calls sub_6ADCE8 with a difference of two pointers for each (a list's length?). **Not known yet:** what else the main thread reads of the chain's results after the wait, and what it gives
back or uses again (frame memory, counters).

## The steps as proposed (each step behind a switch, off by default, one automatic run)

1. **The upper limit**: let the main thread pass the wait and hold it only before the next chain's start. No copy yet: wrong pictures or a crash are possible. It says what
   there is to win, and where it breaks says what is shared.
2. **The chain's own copy**: at the wait, the lines known to change are copied; the chain's transfers read the copy. SPU programs reach main memory by transfers
   only, so one place in the runtime sees them all. Every frame checks for changed lines outside the known set, adds them, and counts them in the log.
3. **Then the ties to the card**: `KZ_OCCLUSION` (older pixel counts) and `KZ_EARLY_BLOCKS`, built already, for the waits at 48B18 and the labels.
4. After that the chain is the longest part at the smoky spot: elf08 (2.4 ms, one thread) shared out, or faster SPU code.

**Dangers:** data freed or moved while the chain still reads it (level streaming, objects that die); one frame more between input and picture, though of shorter frames.

## Timeline

- 2026-12-23: step 1 run, nothing won: [[frame-ahead]].
- 2026-12-23: opened, from the footprint and the changes measured from outside the game.
- 2027-01-02: parked, in a review of all notes.
