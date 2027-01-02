---
id: visible-native
title: "KZ_VISIBLE=1: which objects of a zone are to be seen (elf13), eight planes at once, natively"
digest: "For runs that visibility-native gives back. Exact: 820,000 batches equal. Give c.r[0] back: the interpreter's return address in it sent the caller astray."
chapter: native
plain: "The program that decides what the camera can see tested boxes one at a time. In C++ it tests eight planes at once."
gain: "when it was built: 1.94 → 0.93 ms a frame, 1 % low with a moving camera 153 → 163 fps; now only for runs that visibility-native gives back"
area: spurs
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/visible.cpp
  - runtime/src/spu.cpp
  - runtime/src/spu.h
  - runtime/include/kz/spu_context.h
symbols:
  - Work
settings:
  - KZ_VISIBLE
  - KZ_VISIBLE_CHECK
tests: []
docs:
  - data/visible-2026-12-25.txt
issues:
  - "[[gpu-starved]]"
depends_on: []
related:
  - "[[list-halves]]"
  - "[[particles-before]]"
  - "[[skin-native]]"
  - "[[main-core]]"
  - "[[visibility-native]]"
checked: 2027-01-02
---
## What it does

**[[visibility-native]] does this work now, the whole program natively.** What is here runs only for runs that it gives back (none in the levels tried so far). So `KZ_VISIBLE=0` alone compares nothing.

elf13 is the engine's PortalZonesSPU. Its function 08FD0 (53 % of the program's time) takes up to 256 boxes of one zone and leaves out, in this order: those without the bits asked for; those outside a plane of the view into the zone
(from +20 of the zone's record, unless the whole zone is known to be in view); **those wholly inside a hidden volume** (occlusion by geometry: count at +20 of the arguments, list at +24, 208 bytes each; none at the start of the
second level); those outside every view that looks in (picture, steps of the sun's shadow: 224 bytes each, tied to volumes with a level: once one holds the box, no lower level is asked).
An object of type 0 then has its record read (64 bytes), its number of the frame swapped in at +1C, and its little program run by the interpreter at 05A50 (levels of detail); each mesh of the nodes that draw is tested on its own unless
the whole object was inside. Three lists come out: objects (LS E820), others such as lamps (F850), meshes (FC80); each is sent to memory when full.

`visible.cpp` does all of this but the interpreter. Planes stand side by side (`Planes`), so a box is tested against eight at once; all boxes go through the first test before any record is read, and the records of those left are
prefetched; records and meshes are read where they are, not through transfers.

The translated functions (08FD0, 0DDC0) become a jump to ours when the game code is loaded ([[native-functions]]): no new build.

## Invariants

- `visible` gives back `c.r[0]` and `c.r[1]`: the caller goes on at the address in `c.r[0]` (`door` in native.cpp).
- Sums in the program's order (x, y, z, then the distance), a multiplication and an addition each, never fused, under the SPU's MXCSR (truncate, flush): then every answer is the same bit for bit.
- Reads go the way of `transfer()` in spu.cpp: data first, then `before::any`, `show_kept`, and `stamp` for 64 bytes ([[particles-before]]).
- A word swapped in shared memory: under the line's version word (`line_update`) and `add_kept`; the long way (GETLLAR, PUTLLC) if the line is kept or watched.
- The state of the interpreter lies at +48 of a frame 1664 bytes below the caller's, its code from 2FC00 on; it reads both.
- While the memory recorder runs (`touch`) the original does the work: the recorder sees transfers only.

## Interactions

- KZ_VISIBLE_CHECK=n: every n-th batch first here, on the same local store, which is then put back; what the interpreter stored (`undo`) as well. Then the original. All lists and all that was sent are compared.

## Evidence

[Data](../../docs/data/visible-2026-12-25.txt). Second level right after loading, all our switches, 40 s a view, one run each.

- **Same result:** 820,000 batches compared (76 boxes each, 12 in view, 14 meshes), none different; no box was hidden by a volume there, so that branch is not proven.
- **elf13:** 1.94 to 0.93 ms a frame (still), 1.52 to 0.73 (swinging). On the critical path of the longest tenth of the frames, swinging: 1.85 to 0.65 ms.
- **Frames, swinging:** 1 % low 152.6 to 163.0 fps, 0.1 % 132.8 to 140.8, middle 4.40 to 4.25 ms (the limiter's length).
- **Still:** middle 4.70 to 4.50 ms, 1 % low 159.7 to 160.0, 0.1 % 137.2 to 142.1; **frame to frame p99 worse, 2.27 to 2.93 ms** (at the screen 1.93 to 2.00). The main thread is busy 2.33 ms a frame, not 1.94, and eats most of the gain:
  it shares its core with a job almost half of the time and is 13 to 23 % slower then ([[main-core]]).
- Without our other switches: elf13 1.48 to 0.70 and 0.96 to 0.44 ms; swinging 1 % low 107 to 113, still 103 to 104.
- **Upstream 1.1.0, level of detail 200 %** ([data](../../docs/data/work-1.1.0-2026-12-25.txt)): elf13 2.21 to 1.04 ms (still), 1.52 to 0.77 (swinging); 1 % / 0.1 % low 131 / 119 to 142 / 127 fps and 119 / 106 to 132 / 117. 700,000 batches
  compared there, none different.
- Suites: SPURS 6.6 million checks each with it off and on, 0 failed (it does not run elf13). Pictures alike, nothing flashes.

**What is left** ([data](../../docs/data/visibility-step-2026-12-27.txt), 2026-12-27): 30 % of elf13's time is the interpreter 05A50 (1,200 objects a frame, 8.4 steps each), 42 % this function, 10 % HZB, 9.5 % the walk from zone to zone (04670).
The user, 2026-12-27: "Do you think it could make sense to use our HZBocclusion data  to drive object quality directly instead?" Measured then: the programs decide by one distance, and 99.94 % of the results are those of the last
time. Proposed: keep each object's result with the range of distances it holds for, and run the program only outside it (the same picture, checked against the engine's); then share the batches out to several workers. Always drawing
the best quality costs the drawing thread and the workers more than the deciding (100 to 250 %: 0.4 and 1.0 ms).

## History and pitfalls

- 2026-12-25: allowed only 64 volumes, views or hidden volumes at once and ended the game at 192 views (seen once). Now 512; a batch with more goes to the engine's function (log: "left to the engine").
- 2026-12-25: proposed as "test the boxes natively"; read closely, that loop is 12 % of the function and all plane loops a third: so all of it.
- First version crashed: `c.r[0]` (above). Then 8 of 580,000 batches differed in the first seconds after loading: the trial run's interpreter had remembered new levels of detail, which the original then saw. Undone since: none.
- Shell variables do not live from one command to the next: runs vc-1 to vc-3 and vn-0, vn-1 had none of the other switches on.
