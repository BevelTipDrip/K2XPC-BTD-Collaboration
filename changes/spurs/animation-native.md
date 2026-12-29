---
id: animation-native
title: "KZ_ANIM_NATIVE: the animation jobs (wws24) as a whole in C++, on the game's memory"
digest: "Same order of operations and rounding toward zero, so results are equal to the last bit: keep both. Commands 7, A, 10, 15, 16 go to the translated program."
chapter: native
plain: "The jobs that work out every figure's pose copied their data in and out and ran as translated SPU code. Now they are written in C++ and work where the data lies."
gain: "63 → 11 us a job"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/anim.cpp
symbols:
  - Skeleton
  - Pose
settings:
  - KZ_ANIM_NATIVE
tests: []
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[job-tapes]]"
  - "[[skin-native]]"
checked: 2026-12-28
---
## What it does

A job has {address of a list, joints, further values}. A list: flags, commands (8 bytes and 16 bytes of parameters each), the figure's matrix (+10), the skeleton (+8C), the parameters (+110). The commands work on a stack of poses: 48 bytes a
joint (rotation, place, scale, to its parent), one number for each further value (faces), and weights. Two families: long lists (up to 12 figures, two poses and one between them, stored with matrices; most of the time) and short ones (one
figure from clips). `anim.cpp` does all commands that were seen: 1, 2 clips; 3 blends; 4 to 6, 8, 9 store and load; B root; C weights; D skeleton; E two bones reach; F feet; 11 box; 12 "done" counter; 13, 14, 17 to 19 single joints.

Clips (mark EA02): channels that stay and that move, numbers packed in bits (sign 0 or 1, exponent 0 to 15, mantissa 0 to 31), a rotation as three of its four numbers, cut into parts that begin with a full picture.

## Invariants

- Rounding toward zero, no tiny numbers, and the program's order of additions: only so are the bits the same, and only so can the tapes tell right from wrong.
- On the tape `tasks` one job of 40 differs in the last bit of one joint: rubbish of an earlier job in an unused lane (see below).
- A list with something unknown is given back before anything is written: clips with scales or unpacked numbers, a foot that is held, commands 7, A, 10, 15, 16, more than 128 commands. Never seen in the game so far.
- The list is copied at the start, poses are read when they are used.

## Interactions

- Not together with `KZ_ANIM_SKELETON=0`: the job manager may then skip loading the skeleton, and `j.input` would find an old one.
- The job manager is asked as the program does it, with interrupts off and pending ones handled after each call; `Job::manager` does not do that by itself.

## Evidence

- In the game, second level: 0.71 to 0.14 worker-ms a frame ([data](../../docs/data/native-jobs-2026-12-28.txt)).
- Tape level2 (`k2xtapes.py play wws24 --set KZ_ANIM_NATIVE=1`): 120 of 120 done natively, memory right 119 of 120, no number off. The one differs in the padding behind the last value, where the program sends what an earlier job left.
  54 to 65 us as translated, 9.9 to 11.5 natively; first run of each 57 to 72 against 11 to 13.
- 86,219 random variants of the taped jobs (poses, times, weights, blends, goals; `tools/spu/tapes-mutants.patch`): equal in all but the fourth number of some scales, which the matrices do not use.

- In the game (branch `feature/native-jobs`, all our switches): three views of 25 s in the second level, two views each at corinth-sands and route-spikes, no error; weapon, arms, reloading and a fallen soldier look right (an-1 to an-3).
  Living soldiers from near: for the user's eye.

## History and pitfalls

- 2026-12-28: written by a sub-agent in 46 minutes from the translated program, with a symbolic executor (`tools/spu/sym.py`) that gives each result's exact formula.
- The translated program itself gives slightly other last joints when an earlier job left rubbish in an unused lane: the whole group then takes the inexact root.
