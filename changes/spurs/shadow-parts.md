---
id: shadow-parts
title: "KZ_SHADOW_PARTS: the sun's shadow maps are written by two or three tasks"
digest: "A part's list must stand at the start of a WHOLE block (elf06 writes over it); only the first may clear (0B6C0); later parts have higher marks. Count clears."
chapter: split
plain: "The commands for the sun's shadows were written by one core and were the last thing a frame waited for. Now two or three cores each write a part of them."
gain: "The longest shadow job 0.98 to 0.46 ms; with shared visibility the chain of draw lists 2.27 to 1.29 ms. At the 237 fps limit no difference in the lows can be seen"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/halves.cpp
  - runtime/src/halves.h
  - runtime/src/spurs.cpp
symbols:
  - shadows_make
  - shadows_later
settings:
  - KZ_SHADOW_PARTS
tests: []
docs:
  - data/visibility-step-2026-12-27.txt
issues:
  - giant-ticks
depends_on:
  - list-halves
related:
  - views-shared
checked: 2026-12-27
---
## What it does

elf06 with {description, 0, parameters, counter} writes the sun's shadow maps ({.., small parameters, 0, ..}: a lamp's). It goes through the list of what casts shadows (parameters +78, +7C; 740 of them at the second level), puts each into
the lists of the steps it falls into (three: 47, 165, 556), then writes one step after the other. +570 + 4k is a jump to itself among the card's commands, replaced when step k is written; +580 + 4k is where its last command jumps.

In parts: the list is cut in two or three, each part writes all steps for its piece. What one part has written for a step ends in a gate (a jump to itself in memory of ours), which the next part takes for its +570. So the order stays.

## Invariants

- **The list stands at the beginning of a block of 256 KB, which is the task's first block:** it writes over the list once it has read it. A part's piece has to stand at the beginning of a whole block of its own. (+80, 4000, is not its room.)
- **Each step begins with clearing its map** (0B6C0, method 1D94): the parts after the first leave that out, or the shadows of the first are gone. Seen only in the number of clears a frame: 7 to 8 with one task, 10 to 14 before this.
- Marks: the card gets to a later part's commands of one step before an earlier part's of the next. So the earlier parts have the lower marks and blocks and a table of their own (four frames in turn, five blocks each, from the last 24 of
  [[list-halves]]' 64); else the label passes marks of the engine's blocks that are still to come.
- The counter (argument 4) goes up by the parts added before any runs. One sun to a frame; more than two frames behind: one task.

## Interactions

- [[list-halves]] now has 40 blocks, not 64.

## Evidence

[Data](../../docs/data/visibility-step-2026-12-27.txt). On `feature/views-shared`, this PC only, not in `work`.

## History and pitfalls

- 2026-12-27: three crashes and hangs on the way ("nested call", "unmapped IO offset"): found with a trail of the card's last jumps, which showed one part's commands running into the next part's memory.
- The user the same day: the test's swinging view is violent; slow turns and still views should be compared as well. Since then `slow` in k2xauto.py and k2xviewturns.py. The swing's 8 s were a multiple of the test switch's 4 s, so
  "on" saw only the way back to the middle: now 9 s.
