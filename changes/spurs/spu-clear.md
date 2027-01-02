---
id: spu-clear
title: "spurecomp: the loop that clears a job program's variables is done at once"
digest: "Only the exact four instructions, only zeros, all rounds but the last. Headers for the game code may include no C++ library: players build without it."
chapter: native
plain: "Each particle job cleared 52 KB of its memory 16 bytes at a time. The translator now knows such a loop and does it at once."
gain: "17.3 → 14.6 us a job"
area: spurs
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/155)
files:
  - tools/spurecomp/spurecomp.py
  - runtime/include/kz/spu_ops.h
symbols:
  - clears
  - spu_clear
settings: []
tests:
  - "tests/spurs"
docs:
  - data/particles-2026-12-25.txt
issues:
  - "[[gpu-starved]]"
depends_on: []
related:
  - "[[particle-vertex]]"
checked: 2026-12-25
---
## What it does

Sony's start of a job program clears the program's variables 16 bytes at a time (`stqx`, `ai 16`, `clgt`, `brnz`). For most programs that is little; wws01 has 52 KB: 3,315 rounds in each of 200 runs a frame, 6.9 % of its time. The translator
knows the loop (`clears`, 36 places in all programs) and puts `spu_clear` in front, a memset for all rounds but the last. The loop then does its last round as before, so every register ends as it did.

## Invariants

- Four instructions in that order, a step of 16, five different registers. The value has to be 0 and the range inside the local store, else `spu_clear` does nothing and the loop does all.
- **No `#include` of the C++ library in `runtime/include/kz`:** the players' build of the game code has none (`'cstring' file not found`). Built-ins only.

## Interactions

- The game code is built anew.

## Evidence

[Data](../../docs/data/particles-2026-12-25.txt). wws01 17.3 to 14.6 us a run, on top of [[particle-vertex]]. SPURS suite: 0 failed.

## History and pitfalls

- 2026-12-25: found with `tools/k2xhot.py`, not by reading. A failed build of the game code leaves the old one in place and the game starts with it: look for "game build: done" before measuring.
