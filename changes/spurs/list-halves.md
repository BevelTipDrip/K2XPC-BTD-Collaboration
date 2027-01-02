---
id: list-halves
title: "KZ_LIST_HALVES=4: the geometry pass's draw list is written by up to four tasks, a part each (1 or 2: two)"
digest: "Each part needs a block with a gate, a range of marks, one more on both counters. The blocks are its own (16 MB): shared ones ran out, then one task did it all."
chapter: split
plain: "One worker wrote the whole draw list of the geometry, the longest step of the frame. Now up to four write a part each. The parts are linked by jumps, so the order of drawing stays the same."
gain: "frame 5.3 → 4.8 ms, 1 % low 149 → 164 fps"
area: spurs
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/halves.cpp
  - runtime/src/halves.h
  - runtime/src/spurs.cpp
  - runtime/include/kz/spu_context.h
  - tools/spurecomp/spurecomp.py
symbols:
  - halves_make
  - halves_undo
  - spu_entered
  - our_blocks
  - task_add
settings:
  - KZ_LIST_HALVES
  - KZ_LIST_BLOCKS
tests: []
docs:
  - data/list-halves-2026-12-24.txt
issues:
  - "[[main-thread-waits]]"
  - "[[gpu-half-busy-uneven-frames]]"
depends_on: []
related:
  - "[[lights-early]]"
  - "[[particle-feeders]]"
  - "[[skin-native]]"
checked: 2026-12-25
---
## What it does

elf08 (Gfx.PB.Geometry) writes the commands of the geometry pass: it reads the list of visible objects and a record of each and sorts them (0.12 to 0.19 ms, nothing written), then writes for 1 to 2.5 ms. It was the longest step of the
chain that sets the frame.

With `KZ_LIST_HALVES=1` the runtime adds a second task when elf08 is about to run. Both sort everything, so both have the same order; then `spu_entered` (called at the start of 0ABC8, the function that writes) cuts the queue of sorted
objects: the first task keeps the first half, the second the rest. The order of drawing is the engine's.

**How the commands hang together** (description of 144 bytes, the task's 4th argument): +30 the gate, +34 where the card goes after the last command, +44 the first command's place, +48 the end of that block, +4C, +50, +54 the mark of
the block, lowest and highest. A gate is {a jump to itself, how many still write, the jump that replaces it, 0}. Every block (128 KB of commands) after the first begins with its own, so the queue can work on one while the next is written.
The second half gets a block with a gate; the first half's last command jumps to it, and the second half's to where the engine wanted.

## Invariants

- **Marks:** a block is free when the card's label has passed its mark (frame << 28 | place). Both halves with marks from 100 on would free the second one's blocks while the card still needs them: 100 to 27F and 280 to 400.
- **Blocks of their own** (2D000000 to 2E000000, since b024a2d): all parts but the first get a description with other memory, another table of marks and the card's own label. Marks older than the label are made free at each start, as the
  engine does for its table; one that grew more than ten frames old would count as taken. **Only before a frame's tasks, and only by comparing (`line_update`): never in the middle of a frame** ([[shadow-parts]], the crashes of 2026-12-27).
- **Not only commands for the card lie in these blocks:** the parts put the job lists of the light probes (wws05, B0 bytes each) at their upper end, which workers read some 0.1 ms later. A block given out twice shows as a crash in a job.
- **The first gate stays at 1:** only the first half counts it down. The two counters at the task's end (parameters +AD8, +308) go up by one before either runs.
- Only one of the two starts the lights: +ADC is 0 in the second's copy of the parameters.
- Anything unexpected (flags, a gate not at 1, other block sizes, no free block, under 128 objects): one task as always, ten log lines at most.
- `WATCHED` in spurecomp.py puts the call into the game code: a change there needs the game code built again, and `build.sh generate` for the suites.

## Interactions

- Runs beside [[lights-early]]: the engine's own start of the lights, taken off there, comes from the first half.
- The command thread (queue) is the limit now: busy 4.75 of 4.88 ms in the smoky view.

## Evidence

[Data](../../docs/data/list-halves-2026-12-24.txt). 35 s a view, two pairs in opposite order, before the limiter.

| smoky view | one task | two halves | and [[skin-native]] (one run) |
|---|---|---|---|
| middle frame | 5.28, 5.30 ms | **4.82, 4.78** | 4.61 |
| 1 % low | 149, 149 fps | **163, 165** | 172 |
| 0.1 % low | 137, 137 fps | **146, 147** | 159 |
| frame to frame p99 | 2.18, 2.25 ms | **1.76, 1.75** | 1.38 |

- Light view (at RTSS's 237 fps): no difference with the halves; with skinning too 1 % / 0.1 % low 219 / 210 fps, 211 to 212 / 196 to 203 without either.
- The geometry pass ends 2.38 ms after the first elf13, not 3.21 (smoky), 1.18, not 1.62 (light); its work is 2.63 worker-ms, not 2.30.
- Draws as before (1,688 and 1,696; 1,660 and 1,673 without), no flashing, pictures the same. SPURS suite: 7 million checks in each of three variants, 0 failed; it does not run elf08.

## History and pitfalls

- 2026-12-24: built, in `work`. Read first: how the engine's command writer links blocks (elf08 04208, 04A28, 06C60, 08688).
- **"No free block" was not only at loading**, as this card said until 2026-12-25: the log stopped after ten lines. The 90 shared blocks hold 60 to 76 in use, and more when the game gets further ahead of the card. Then one task did all, 3.7 to
  4.8 ms instead of 1.8. While shooting: 8 of 1,313 rounds; with [[particles-half]] 67 of 1,280, and standing half of the rounds had fewer than four parts. With blocks of their own: none of 2,168
  ([data](../../docs/data/particles-half-2026-12-25.txt), F). **A fallback has to be counted, not logged a few times.**
- On in the versions the user has played since 2026-12-26; not looked at by itself. Measured in one place of one level.
- spurecomp.py writes a function's entry in two places (emit_function, emit_flow); the second is the one in use.
- 2026-12-24, 02:08: `KZ_LIST_HALVES=2, 3 or 4` is the number of parts (1 means two, as before). With three the lists end 2.03 ms after the first elf13, not 2.32, but then the shadows' (elf06) are last, at 2.28. The frame did not get
  shorter by it alone (one run: 4.61 and 4.66 ms, the lows equal). Two parts stay the choice.
- **2026-12-24, by itself on plain 1.0.9: no gain** (smoky 1 % low 112 and 102 fps without, 83 and 103 with; [data](../../docs/data/upstream-first-2026-12-24.txt)). It pays once the main thread waits less.
- **2026-12-25, four parts** (`KZ_LIST_HALVES=4`) on upstream 1.1.0 at level of detail 200 %, where elf08 is half again as long ([data](../../docs/data/work-1.1.0-2026-12-25.txt)): two, three, four parts give 1 % low 142, 146 to 150, 152 fps
  and 0.1 % low 127, 127 to 132, 140 (still); 132, 138 to 142, 142 and 117, 122 to 127, 125 (swinging). On six cores four are no worse than two. From here on four is what we play and measure with.
