---
id: post-at-once
title: "KZ_POST_AT_ONCE: the post effects are started without waiting for the picture"
digest: "Only with present-thread: alone drawing gets uneven (1 % low 222 to 153). Never while the SPUs do the effects: post_on_gpu; post_wait() where they get a frame."
chapter: waits
plain: "At the end of every frame the processor waited until the graphics card had finished the picture, for post effects that the card itself now makes. Nothing on the processor's side needs it any more."
gain: "With present-thread: what moves is shown wrong by over 0.25 ms in 0.2 to 0.4 % of the frames, not in 27 to 39 %. The wait before the flip that is gone was 3.0 to 3.8 ms"
area: renderer
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/150)
files:
  - runtime/src/gpu/state.cpp
  - runtime/src/gpu/post.h
  - runtime/src/post.cpp
symbols:
  - signal_at_once
  - post_wait
settings:
  - KZ_POST_AT_ONCE
tests: []
docs:
  - data/cap-fight-2026-12-27.txt
  - data/present-thread-2026-12-28.txt
issues:
  - even-pace
depends_on:
  - present-thread
related:
  - frames-ahead
  - queue-stages
checked: 2026-12-28
---
## What it does

Once a frame the engine's commands raise the user interrupt (method EB00). Its handler, `sub_0054CE18`, starts the post effects and a job that opens the gate in front of the flip. On the console the SPUs made the effects from the finished
picture, so the port let the interrupt wait like a label until the card was done ("the handler starts jobs that read what was drawn: never before it has arrived", gcm.cpp). Since upstream's 15 December the card makes them itself (docs/POST.md:
"nothing is copied to main memory"); the wait stayed. In the user's captures it was the last thing before the flip in 99.9 % of the frames: 3.0 to 3.8 ms at the gate.

Now `release` hands it over when the queue gets to it, while `post_on_gpu` says that the frame before was the card's. `KZ_POST_AT_ONCE=0`: waits; 3: by turns of two seconds. Upstream's own test switch `KZ_SIGNAL_NOW` does the same without the condition.

## Invariants

- **The SPUs still make the effects in some frames** (a graph that `post_parse` does not understand, F9, KZ_POST_GPU=0, a capture). The handler decides that after the interrupt, so there it calls `post_wait()`: until the batch that was open at
  the interrupt is done. The batch goes out when the queue idles at the gate, as for labels held before.
- The interrupt passes labels that are held (E0010480 and others) and copies to the guest: nothing in the handler reads either.
- One interrupt a frame, with nothing else behind it (3,563 for 3,579 flips).

## Interactions

- **[[present-thread]]: needed.** Without it the drawing thread runs ahead and piles up behind the thread that sleeps in the limiter: drawn 1 % low 222 to 153 fps, the present calls 200 to 218, no better on the whole.

## Evidence

[The captures that led to it](../../docs/data/cap-fight-2026-12-27.txt), [the runs](../../docs/data/present-thread-2026-12-28.txt). In `work` since 2026-12-28. The user, 2026-12-28: "The post effects should just be part of the GPU
generating its frame, if the CPU doesn't touch it, there's no reason to make it wait."

## History and pitfalls

- 2027-01-02: the gain line said "the frame's work is done 6 ms earlier" until today. No source for that figure was found; 3.0 to 3.8 ms at the gate is what the captures show.
- 2026-12-28: found with WPR, PresentMon and KZ_WAITS on one clock, at a wall with hardly any load. First thought to be a timer's grid (the engine's blank at 1,000 Hz): measured, not so.
