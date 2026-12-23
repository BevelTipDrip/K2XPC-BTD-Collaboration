---
id: gpu-half-busy-uneven-frames
kind: issue
title: "In a level: about 115 fps, 0.1 % lows 66 and highs over 150, with the GPU only about 50 % busy"
state: in progress
priority: high
opened: 2026-12-22
updated: 2026-12-22
cards: []
docs:
  - building-and-tools.md
issues:
  - "[[performance-fixes]]"
---
## Now (2026-12-22)

**Seen by the user** (2026-12-22, the player build of 1.0.7, `build\package\K2XPC`, started 20:23): "Once loaded into a
level, the frame rate average is around 115, but it's swinging wildly between 66 FPS .1% lows, and 150+ highs. And you
know what? GPU usage is only 50%." Which level, which settings and which tool showed the numbers: not yet recorded.

**The user's hypothesis, not yet tested**: "something is starving the GPU, work is being handed over unevenly. Usually
that's due to synchronous data transfers that make things wait." First targets: readbacks, pipeline drains, transfers
over PCIe.

Other explanations to tell apart from it [inferred, from the code's structure, none checked]: the command-queue thread
(one thread translates every RSX command into Vulkan) or the game's own threads (PPU main thread, SPU jobs) cannot feed
the GPU fast enough, which also leaves it half idle; pipeline creation (`pipeline_pending`, "compiling"); the frame
pacing itself (`batch_wait`: the queue stays at most two frames ahead of the display).

**What the runtime already counts** (`runtime/src/gpu/state.cpp`, read 2026-12-22), with no switch: every 600 frames a
`gpu: flip ...` line in the log with the GPU's own time per frame, the waits for the GPU (count and microseconds),
surface loads, **copies to the guest** (GPU to CPU readbacks), takeovers, uploads (count and KB), write faults and
pipeline-creation stalls (count and microseconds); at exit the totals and why frames were "set aside". So the run of
2026-12-22 has already measured part of the question.

Next step: when the user closes the game, read that run's log (`build\package\K2XPC\userdata\k2xpc.log`; locked while
the game runs) and turn the 600-frame lines into rates per frame: GPU ms per frame against the frame time (does it
agree with 50 %?), wait time per frame, readbacks and uploads per frame, compile stalls. Measured and inferred kept apart.

Then, each with the user's go and one change per run (gpu-profiling and frame-jitter-capture skills):
1. The same spot with a quiet log, `KZ_FRAMES` (every flip's time) and PresentMon (GPU active per present): are the slow
   frames ones where the GPU sat idle, or ones where it worked longer?
2. Attribution: `KZ_SLOW=<ms>` logs the counters of each frame longer than that (waits and their microseconds, copies
   to the guest, loads, uploads, pipelines, and the queue thread's time in `draw()` by part); `KZ_TIMELINE=flip` with
   `tools/bench/tl.py` / `chart.py` shows what the queue waited for over a few frames. Both print, so their frame times
   are not the lows.
3. If the GPU is idle in the slow frames and our counters are quiet: WPR JitterGpu (the user runs it) for what the CPU
   threads did and what the GPU queue held.

A reference point [inferred]: upstream's Corinth Sands benchmark (README; RTX 3080, i7-13700KF, ORIGINAL, no limit)
gives 234 average and 146 1 % low at 1440p, 208 / 146 at 4K. Our `sands.py` run on the same spot (needs a save at its
checkpoint) would show whether this PC is far from that.

Questions for the user: which level and spot; resolution, MSAA, post-processing resolution, frame limit, display mode
and V-sync; which tool showed the GPU usage and the lows.

## Ruled out

None yet.

## Evidence

- 2026-12-22: the user's numbers, quoted above.
- 2026-12-22, read in the code: the counters and the 600-frame log line (`state.cpp`, the `gpu: flip` line), `KZ_SLOW`
  (same file), the exit report `backend_report`.

## Timeline

- 2026-12-22: opened from the user's first in-level run.
