---
id: less-spinning
title: "Linux: the presenting thread sleeps until 0.12 ms before its call, instead of watching the clock for 1.2 ms"
digest: "No sleep longer than 500 us here, or the processor takes the state it needs 350 us to leave. On Windows a sleep ends up to 0.5 ms late: there it stays awake."
chapter: port
plain: "The thread that hands over the pictures looked at the clock without a break for the last 1.2 ms of every frame. On the Steam Deck, where everything shares 15 watts, that was 1.7 ms of processor time a frame for nothing. Now it sleeps nearly to the end."
gain: "not measured yet"
area: present
status: active
default: on
origin: ours
upstream: no
files:
  - runtime/src/gpu/vk.cpp
  - tests/rsx/host.cpp
symbols:
  - doze
  - presenter_for_limiter
settings:
  - KZ_AWAKE_US
tests: []
docs:
  - data/cheaper-work-2026-12-31.txt
  - data/deck-cpu-2026-12-31.txt
issues:
  - "[[deck-battle]]"
depends_on:
  - "[[present-thread]]"
related:
  - "[[screen-rate]]"
checked: 2026-12-31
---
## What it does

A picture on a beat waits for its moment in `presenter_for_limiter`. Until 1.2 ms before it slept in steps of half a millisecond, then it looked at the clock all the time: right on Windows, where a sleep ends up to half a millisecond late.
On Linux a sleep ends within some 20 us of its time (timer slack 1 ns, `nap`). So `doze` stays awake there only for the last `KZ_AWAKE_US` (120).

## Invariants

- No single sleep is longer than 500 us. The Deck's deepest idle state (C3) needs 350 us to come back and is for 700 us and more: with the next timer nearer than that the kernel does not take it [inferred from the state's numbers, to be confirmed by the count below].
- `pace_images` is still called between the sleeps: the next image may arrive meanwhile.
- Never under `queue_mutex` ([[present-thread]]).

## Interactions

- The log's line `KZ_BEAT` counts pictures handed over more than 0.1 ms after their time though they were ready: if that rises, `KZ_AWAKE_US` is too small.
- Windows: unchanged.

## Evidence

Why: [data](../../docs/data/deck-cpu-2026-12-31.txt), 3 (the presenting thread 1.7 ms a frame at 80 Hz, nearly all of it looking at the clock). Built; on the Deck not run yet.

## History and pitfalls

- 2026-12-31: one of the two fixes the user agreed to ("The first two fixes make sense").
