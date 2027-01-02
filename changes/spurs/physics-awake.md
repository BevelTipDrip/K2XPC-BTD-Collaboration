---
id: physics-awake
title: "KZ_PHYSICS_AWAKE=us: the physics' tasks look longer for their next job before they sleep"
digest: "Rejected: hardly any sleep left, and the wait for a step is the same. The tasks wait for work that is not there yet, not for Windows to wake them."
chapter: waits
plain: "The physics' workers fall asleep between short jobs. Keeping them awake changed nothing: the next job was not there any sooner."
gain: "none: the wait for a physics step 1.18 and 1.31 ms without it, 1.21 and 1.31 with it"
area: spurs
status: rejected
default: off
origin: ours
upstream: no
files:
  - runtime/src/spu.cpp
symbols:
  - wait_event
settings:
  - KZ_PHYSICS_AWAKE
tests: []
docs:
  - data/physics-native-2026-12-26.txt
issues:
  - "[[explosion-rays]]"
depends_on: []
related:
  - "[[physics-tasks]]"
checked: 2026-12-26
---
## What it does

30 % of elf00's samples lie in the wait for the next job. `wait_event` looks for some 50 us and then sleeps until the line changes; with this switch elf00 and elf01 look for so many us first. Only on `feature/collide-native-2` (a44b510, not pushed).

## Invariants

- None: not kept.

## Interactions

- None.

## Evidence

[Data](../../docs/data/physics-native-2026-12-26.txt), H.

## History and pitfalls

- 2026-12-26: the idea was that each sleep costs some 10 us of waking in a chain of short jobs. It does not show.
