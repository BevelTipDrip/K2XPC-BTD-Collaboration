---
id: card-watch
title: "KZ_CARD_WATCH: a thread waits for the card, the drawing thread only looks"
digest: "Only the watching thread waits on a fence. A batch is taken back after done_id has passed it, in batch_wait too, or its fence is reset under a waiting thread."
chapter: often
plain: "The thread that draws asked the card some 200 times a frame whether it was done, each time through the system. Now another thread waits for the card and writes down how far it is."
gain: "with probe-homes 0.13 of 2.33 ms a frame of the drawing thread (second level); asking was 7.5 % of its time"
area: renderer
status: active
default: mixed
origin: ours
upstream: no
files:
  - runtime/src/gpu/vk.cpp
symbols:
  - card_watch
  - card_sent
  - batch_poll
  - batch_wait
settings:
  - KZ_CARD_WATCH
tests:
  - tests/rsx (scenes; KZ_CARD_WATCH=1)
docs:
  - data/long-ticks-2026-12-31.txt
  - data/beach-versions-2026-12-31.txt
  - data/bridge-2026-12-31.txt
issues:
  - "[[drawing-thread]]"
depends_on: []
related:
  - "[[probe-homes]]"
checked: 2026-12-31
---
## What it does

`batch_poll` is called every 16 draws while a label or a pixel count is on its way, at each label and at each tick of the queue. It asked `vkGetFenceStatus`, which on Windows with NVIDIA goes into the system (ZwWaitForMultipleObjects). Upstream has a way round
that for Mesa (`may_be_done`), not for Windows. Now "card watch" waits for the fences one after the other and stores the number of the last finished batch in `done_id`; the drawing thread compares numbers.

## Invariants

- One thread waits on fences while it is on. `batch_wait` waits for `done_id`, not for the fence.
- The recorder tells of each batch only after its submit (`card_sent`).
- Ten seconds without an end, with somebody waiting, or an error of the device: fatal, as before.

## Interactions

- Off on Linux: there the time stamp is looked at first.

## Evidence

- tests/rsx scenes with it, and with [[probe-homes]] as well three times: 762 checks, 0 failures, 0 validation errors.

- In the game (second level, turning, VRR 237, one run each): the drawing thread busy 2.33 ms a frame before, 2.20 with it and [[probe-homes]]; lows at the cap in both ([data](../../docs/data/beach-versions-2026-12-31.txt)).
- At the bridge (the drawing thread is the limit), with [[probe-homes]]: 1 % / 0.1 % low 164.6 / 148.1 to 180.0 / 169.6, frames over 5 ms 22.1 to 7.5 % ([data](../../docs/data/bridge-2026-12-31.txt)).

## History and pitfalls

- 2027-01-02: in the public release 0.2.0. "This PC only" and "not pushed" below were true on their day.
- 2026-12-31: found with KZ_GPU_PROFILE (the exe's PDB has to lie beside it), built with the user's go in the test version (feature/card-watch, this PC only).
- **2026-12-31, 12:06, in the version the user starts** (the user: "Yes, got can put those in the normal version."): `release/btd-0.1` d62aea1 (this PC only, not pushed; package play-release, the exe before it kept as K2XPC.before-probes.exe), without the boxes in pieces. Once at the bridge: 187.7 / 174.5 at the screen (1 % / 0.1 % low), 164.6 / 148.1 before. Not on the Deck.
