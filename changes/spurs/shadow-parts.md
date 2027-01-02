---
id: shadow-parts
title: "KZ_SHADOW_PARTS: the sun's shadow maps are written by two or three tasks"
digest: "A part's list must stand at the start of a WHOLE block (elf06 writes over it); only the first may clear (0B6C0); later parts have higher marks. Count clears."
chapter: split
plain: "The commands for the sun's shadows were written by one core and were the last thing a frame waited for. Now two or three cores each write a part of them."
gain: "With shared visibility, without a limit, 8 cores, two frames ahead: 1 % low 223 to 251 standing, 204 to 227 swinging, 211 to 235 fps shooting. One frame ahead: nothing"
area: spurs
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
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
- The block with the list, which the last part goes on with, has a mark above all of the sun's (702 with 601 to 700), so it stays taken until the card is through with them. Checked in every frame.
- **`our_blocks(d, false)`: the memory only. Old marks are made free at the beginning of the geometry pass and nowhere else** (below).
- The places +570 and +580 can still be empty when the job starts (once in some 3,000 frames): the engine clears them and fills them in 0.02 to 0.1 ms later, the last step first. Then one task does it all. Never a value from an
  earlier frame: in 16,384 jobs every filled place had a jump to itself.
- The counter (argument 4) goes up by the parts added before any runs. One sun to a frame; more than two frames behind: one task.

## Interactions

- [[list-halves]] now has 40 blocks, not 64.

## Evidence

[Data](../../docs/data/visibility-step-2026-12-27.txt). In `work` and in the play command (3) since 2026-12-28. After the correction of 2026-12-27: five runs of 130 s of shooting without a limit, 211,000 frames, no crash, 1 % / 0.1 % low 230 to 233 / 195 to 200 fps
(one run without both changes: 187 / 152). Suites: text 230, pad, renderer 762 checks in nine variants, SPURS 627: 0 failed.

## History and pitfalls

- **2026-12-27, two crashes in jobs, minutes into runs without the frame limit: two tasks had got the same block.** "policy0: waits for events 2 but holds no reservation"; "wws05: DMA write of unmapped guest address AE803B00". `shadows_make` called
  `our_blocks`, which reads each mark of [[list-halves]]' table and made old ones free with a plain store, in the middle of a frame: a part of elf08 that took the block between the two lost it to the next one. Job lists lie in those blocks.
  - Proven with the gap between reading and storing widened to 2 us (test switch): the old way crashes within seconds with the same message; the old way without KZ_SHADOW_PARTS does not (8,100 frames); the corrected one does not (7,900).
  - How it was found: the last job lists of each worker kept in a test version and printed: they lay at 2D2BF380 and 2D22D200, our own blocks. Wrong turns before that: the mark of the list's block, overlapping writes of the parts
    (KZ_WAITS_TOUCH: none; each part writes at most 47 KB, into its own first block), the light probes' way back to the original.

- 2026-12-27: three crashes and hangs on the way ("nested call", "unmapped IO offset"): found with a trail of the card's last jumps, which showed one part's commands running into the next part's memory.
- The user the same day: the test's swinging view is violent; slow turns and still views should be compared as well. Since then `slow` in k2xauto.py and k2xviewturns.py. The swing's 8 s were a multiple of the test switch's 4 s, so
  "on" saw only the way back to the middle: now 9 s.
