---
id: feeder-native
title: "KZ_FEEDER_NATIVE: the particle manager (wws03), which hands out the update's jobs, as a whole job in C++"
digest: "Being written. Nearly everything it touches is changed by others at the same time: locks, counters and the job list exactly as the program, sleepers woken."
chapter: native
plain: "One job hands out the 400 to 600 small jobs of each particle update, and every frame waits for it. It copied 4 MB in 10,000 pieces for that."
gain: "being written"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/feeder.cpp
symbols: []
settings:
  - KZ_FEEDER_NATIVE
tests: []
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[particle-feeders]]"
  - "[[particle-update]]"
checked: 2026-12-28
---
## What it does

See the head of `feeder.cpp`. A sub-agent is at it.

## Invariants

- Locks, counters and the job list follow the program's protocol, as wws02 and the other feeder ([[particle-feeders]]) work on the same lines.

## Interactions

- [[particle-feeders]]: two of them at once. [[particles-half]], [[particles-before]].

## Evidence

- As translated: 0.66 to 1.3 ms a run, 4.2 MB in, 0.8 MB out, 10,412 transfers. Natively: not measured by us yet.

## History and pitfalls

- 2026-12-28: begun.
