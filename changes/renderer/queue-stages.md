---
id: queue-stages
title: "KZ_QUEUE_STAGES=1: one thread reads the commands, another draws"
digest: "One thread reads, one draws: 22 to 25 % less for the drawing thread. On by itself; KZ_STAGES_CORE is not. The reader's own cost: reader-rests."
chapter: split
plain: "One thread read the game's graphics commands and also recorded them for Vulkan. Now one reads and one records."
gain: "that thread's work 4.6 → 3.5 ms a frame; helps only where it is the limit"
area: renderer
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/gcm.cpp
  - runtime/src/queue_pipe.h
  - runtime/src/gcm.h
  - runtime/src/rsx_main.cpp
  - runtime/src/rsx_backend.h
  - runtime/src/gpu/state.cpp
symbols:
  - stage_main
  - stage_method
  - stage_methods
  - stages_start
  - backend_plain
settings:
  - KZ_QUEUE_STAGES
  - KZ_STAGES_CORE
tests: []
docs:
  - data/queue-stages-2026-12-24.txt
  - study-medievil-performance.md
issues:
  - "[[main-thread-waits]]"
  - "[[gpu-half-busy-uneven-frames]]"
depends_on: []
related:
  - "[[decals-first]]"
  - "[[list-halves]]"
  - "[[frames-ahead]]"
  - "[[wait-audit]]"
  - "[[reader-rests]]"
checked: 2027-01-02
---
## What it does

After the user's hint at MediEvil's stage A and stage B. The reader ("gpu reader") goes through the command stream, waits for jobs (gates) and labels, and keeps a copy of the registers: a write that changes nothing goes no further. What is left
goes in order through a ring (`QueuePipe`) to the renderer's thread ("gpu queue"), which does all it did before: draws, labels, flips, user signals.

`KZ_STAGES_CORE=n`: the two on the two halves of core n (affinity).

## Invariants

- **A label is used again and again.** Before the reader waits for one, the renderer has to be past the last command that writes it (`written_label`), or the reader sees the value of the time before and goes on too early.
- Only registers of the kinds STATE and NOTED are held back when unchanged, and a packet with any of them goes through the copy whole. Nothing else may write `reg` while the stages run (setting commands aside does: not used then).
- The read position (control +4) equal to the written one means "all done": told only when the renderer has emptied the ring.
- Not while commands are recorded (KZ_CAPTURE, KZ_BUGS). With the post effects on the SPUs the overlap of frames ("set aside") is off.
- The renderer finishes an open batch when it has nothing to do only if the reader says that it is waiting itself (`waiting`); else every short gap would end a batch.

## Interactions

- In December it helped only together with [[decals-first]] and [[particles-before]]. particles-before is off since 2027-01-01; this stays on, as the reader's work was cut ([[reader-rests]]).
- [[frames-ahead]]: as long as the renderer is the limit, the game gets ahead and its ticks do not show. With the stages the game's side is the limit, and they show again.

## Evidence

- **2026-12-26, taken out of the full set** ([data](../../docs/data/one-by-one-2026-12-26.txt)): average 237 to 226 fps, 1 % low standing 204 to 181, moving 205 to 166, shooting 179 to 155. The largest single part of what the series for upstream still lacks.

**On 1.1.0, with the twelve steps before it and [[decals-first]], [[particles-before]], [[tick-spread]] (2026-12-24, 17:09; two runs each, [data](../../docs/data/series-second-half-2026-12-24.txt)):** second level average 155 to 174 fps, 1 % /
0.1 % low 132 / 124 to 137 / 130, frame to frame p99 1.87 to 2.24 ms; Corinth Sands towards the smoke 198 to 219, 161 / 154 to 170 / 155, 1.40 to 1.85; the way round 1 % low 218 to 200; six cores 1 % low 140 to 125. So off by default.
The core is chosen by itself there (the third from the end of the fast ones), and it works while the F9 recorder stands ready ([[f9-recorder]]): before, it did not start for anyone who used the launcher.
**With [[decals-first]] and [[particles-before]] (2026-12-24, 03:03):** the smoky view reaches 237 fps, presents 1 % low 223 and 224 fps, 195 without the stages (one run). Before the limiter the frames are less even with the stages
(p99 2.1 ms, 1.4 without). What follows is from before those two.

[Data](../../docs/data/queue-stages-2026-12-24.txt). Smoky view, before the limiter; the set of [[list-halves]] with KZ_SKIN=1.

- **The renderer's work** a frame: 4.59 ms, 3.98 with the stages, 3.44 to 3.60 with both on one core.
- **Frames**, two pairs of 35 s in opposite order, stages on core 5 and the geometry pass in three parts against two: middle 4.61 to 4.43 and 4.50 to 4.34 ms; **1 % / 0.1 % low 178 / 165 to 169 / 147 and 178 / 162 to 175 / 159 fps**; frame
  to frame p99 1.31 to 2.00 and 1.39 to 1.84 ms. Light view: 1 % low 216 to 213 and 222 to 212 fps.
- **On threads of their own** the SPU work of a frame took 6 % longer (30.7 to 32.4 worker-ms), on one core not (31.0). A thread that spins costs its neighbour on the core nothing here (measured apart: 100 %; MWAITX 98 %, and it wakes after
  419 ns, not 49), so the likely reason is where Windows puts the threads [inferred].
- The ring alone: 90 million items in three runs, none lost, changed or out of order. SPURS suite with and without: 0 failed. Renderer suite: 577 checks in each of 5 variants and all programs, 0 failed (it does not use the reader).

## History and pitfalls

- **2026-12-28, open, found by the upstream author by reading (pull request 133): can freeze for good.** The reader touches a page the card owns and sleeps until `watch_service`; a renderer with an empty pipe calls that only while the reader has said `waiting`. Not seen in 868 logs. To do: it also looks at `watch_waiting`.
- 2026-12-24: built. Where the renderer's time goes, before: 27 % reading and decoding commands, some 15 % constants and indices, 2.6 % asking the driver 100 times a frame whether a batch is done (`batch_poll` in draw_now).
- To move to the reader next, if draws become the limit: vertex constants and indices (they need only registers and the game's memory).
- MediEvil's and Bloodborne's gain (18 to 19 %) came where that thread was the only limit.
- **2026-12-28, the freeze, put right** (`fix/freeze-and-unmap` 0be066a, this PC only): an empty renderer also does its idle work when `watch_waiting` says that somebody waits for memory of the card. Forced on purpose (`test/reader-fault`: the reader touches such a page every 3,000 commands): without it the game stood still after 4 of them, with it more than 4,096 went by. (On quitting that run, at 4.5 fps, "gcm interrupts" wrote to address 0; in none of 700 other logs.)
- 2026-12-28, 13:17: the correction is in `work` since 7ef59d8.
