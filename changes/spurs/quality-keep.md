---
id: quality-keep
title: "KZ_QUALITY_KEEP: an object's level of detail and parts are kept from the last time, while nothing they depend on has changed"
digest: "Only for runs that visibility-native gives back. Own box if bit 2 of a node's flags is CLEAR (05EB0); entries of any size, the big programs are most of it."
chapter: often
plain: "In every frame the game worked out anew how detailed each of some 1,200 objects should be. It nearly always comes to the same, so the answer is kept until something changes."
gain: "when it was built: the visibility step 11 to 22 % shorter, its long runs after a logic tick 9 to 17 %, exact in 21 million cases; the native visibility program has nothing left for it to save"
area: spurs
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/visible.cpp
symbols:
  - quality::sum_of
  - quality::recall
  - quality::keep
settings:
  - KZ_QUALITY_KEEP
tests: []
docs:
  - data/visibility-step-2026-12-27.txt
issues:
  - giant-ticks
depends_on:
  - visible-native
related:
  - hzb
  - "[[visibility-native]]"
checked: 2027-01-02
---
## What it does

Each object in view has a program: a tree that elf13's interpreter (05A50) walks, some 10,000 steps a frame for 1,200 objects. It says which parts are drawn and at which level of detail. All kinds of nodes go by what stands in the
tree, but for kind 3 (05E60): the distance from the camera to the nearest point of a box, `max(0, times * distance + plus)`, against a list of distances at +68, as they are and 5 % less and more.

Kept for each program and option: a sum of all its bytes; for each node of kind 3 the marks on either side of its distance; and the nodes that draw, with their detail. While the sum is the same and each distance lies between the same
marks (with a margin of 1e-4), the program would do exactly the same, and is not run. A level on its way in or out counts in the tree itself (+64), so the sum changes and the program runs.

The program is copied straight into the local store, not by a transfer. A part's note of its level (mesh + 180) is written only if it is another one.
0: always run. 2: both, compared. 3: by turns of two seconds. `KZ_VISIBLE_CHECK=n` compares the finished lists with the engine's own function.

## Invariants

- The sum covers `code` to `code_end`: everything the interpreter reads but the camera, the object's box, the two factors and the option. A program that does not fit the window (0xA080 bytes) is always run.
- Places are read without a lock: a number that is odd while somebody writes, and looked at again after the copy. A place that needs more room gets a new piece; the old one is never freed, as somebody may be reading it.
- Kept only if the sum is the same after the run.

## Interactions

- **[[visibility-native]] does not use it** (on by itself since 2026-12-29): it walks the program where it lies and reads only the nodes it passes. So this is at work only in runs that are given back to [[visible-native]].
- [[hzb]]: what is hidden is left out before.
- The recorder of memory (`touch`) and KZ_VISIBLE=0 leave all this to the engine's code.

## Evidence

[Data](../../docs/data/visibility-step-2026-12-27.txt), the user's route.

## History and pitfalls

- 2026-12-27, the user: "Do you think it could make sense to use our HZBocclusion data  to drive object quality directly instead?" Measured first: 99.94 % of the results are those of the last time; more detail costs the drawing thread more
  than the deciding costs.
- First form: at most 12 levels and 16 parts to an entry, and a slow sum (547 cycles). It gained 3 %: the 12 % that did not fit were 60 % of the work.
