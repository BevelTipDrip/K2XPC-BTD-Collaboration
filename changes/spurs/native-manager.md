---
id: native-manager
title: "KZ_MANAGER_NATIVE: jobs that are native themselves go from list to list without the translated job manager (being written)"
digest: "Being written, not used yet. A job is taken and the worker's number set in one store; who finds the list empty looks again after lowering the ready count."
chapter: native
plain: "The game's job manager copies program and data of every job into a small memory first. Nearly all jobs are done natively now and need none of that. Those are to be taken straight from the list."
gain: "none yet: being written"
area: spurs
status: active
default: off
origin: ours
upstream: no
files:
  - runtime/src/manager.h
  - runtime/src/native.cpp
  - runtime/src/native.h
symbols: []
settings:
  - KZ_MANAGER_NATIVE
tests:
  - tests/manager
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[deck-battle]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[skin-groups]]"
  - "[[particle-groups]]"
  - "[[loads-used]]"
checked: 2026-12-31
---
## What it does

To come. So far (branch feature/native-manager): the protocol of the list as others see it, natively, and a test of it. The translated manager still does all the work.

## Invariants

- A job is taken and the worker's own number set in one store ([[skin-groups]] tells what the main thread reads from those numbers).
- Whoever finds the list empty lowers the ready count and then looks once more, or a wake-up is lost.
- All doubts about a job are settled before it is taken; no job waits for one that is still to begin ([[particle-groups]]).

## Interactions

None yet.

## Evidence

`tests/manager` (no code of the game): six workers, natively, as a model of the translated manager, and from one to the other, on lists that run dry, fill up, have barriers and are used again: 4.6 million jobs, each once. Of twelve deliberate errors it notices nine.

## History and pitfalls

- 2026-12-31: begun by a sub-agent after the user's "I also think the native job manager and cheaper drawing are worth it".
