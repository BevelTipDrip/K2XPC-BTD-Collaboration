---
id: copies-later
title: "KZ_COPIES_LATER: copies before a label only when it is stored"
digest: "Right (14.6 million copies, 0 wrong) but worth 0.1 ms: the two rounds a frame that are left wait for the recorder. Needs a helper that copies at once."
chapter: split
plain: "Before each signal to the game, the thread that draws copied all vertices it had put off. Nearly all signals wait for the card anyway, and by then another thread has made the copies."
gain: "0.1 ms a frame of the drawing thread, not the 0.57 hoped for; lows unchanged"
area: renderer
status: rejected
default: off
origin: ours
upstream: no
files:
  - runtime/src/gpu/state.cpp
  - runtime/src/gpu/vk.cpp
symbols:
  - release
  - deliver
  - chores_open
  - settle_now
settings:
  - KZ_COPIES_LATER
tests:
  - tests/rsx (scenes; KZ_COPIES_LATER=1)
docs:
  - data/long-ticks-2026-12-31.txt
  - data/bridge-2026-12-31.txt
issues:
  - "[[drawing-thread]]"
depends_on: []
related:
  - "[[vertex-keep]]"
  - "[[queue-stages]]"
checked: 2026-12-31
---
## What it does

Copies of vertices and textures are put off (`chore`): the recorder makes those of a batch before it records it. After a label the game may use the memory of the draws before it again, so `release()` made all open ones first, on the thread that draws
(`chores_settle`). At the bridge that is 40 times and 0.57 ms a frame, while 38.4 of the labels are not stored then but held until the card is done.

Now `release()` copies only for a label that is stored at once: the end of a frame (E00104B0, may be early), the user interrupt, and any label with nothing held before it. A held one remembers its batch, and `deliver()` asks before it stores it.

## Invariants

- No label is stored while a copy from before it is open. Labels go in order as soon as what is before them is done, and that may be before their own batch is even handed over: hence the question in `deliver()`, not a guess.
- A range that is drawn twice in a batch is copied once ([[vertex-keep]]). That stays right: between the two no label has been stored, so the game has not touched it.

## Interactions

- More copies for the recorder: it was busy 1.75 of 4.96 ms at the bridge.
- **To watch:** upstream had put such copies off once and stopped, as the water at a window went away for a while: the engine may use memory again "once the queue has read past a draw, without a label". `KZ_CHORE_CHECK=1` sums each range when it is put off and
  when it is copied, and tells of any that changed.

## Evidence

[Data](../../docs/data/bridge-2026-12-31.txt), at the bridge. KZ_CHORE_CHECK over the whole way: 14.6 million copies, none changed. Copies before labels 38 times and 0.55 ms a frame to 2 times and 0.11 to 0.34; by turns of 2 s in one view the thread is busy 3.78 against 3.88 ms,
the lows are the same. tests/rsx scenes 762 checks, 0 failures.

## History and pitfalls

- 2026-12-31: found in the user's recording at the bridge, built with the user's go in the test version (feature/copies-later, this PC only).
- 2026-12-31: left out of the test version again: too little for what it changes. The end of a frame and the interrupt still need all copies, and then the recorder is in the middle of them.
