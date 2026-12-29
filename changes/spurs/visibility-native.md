---
id: visibility-native
title: "KZ_VISIBILITY_NATIVE: the visibility program (elf13) natively as a whole"
digest: "Views sorted with the program's own quicksort. Whoever does SPU arithmetic outside spu_run must set its rounding (cut off). =2, =3 compare in the game."
chapter: native
plain: "In every frame it is worked out anew which things of the level can be seen. To be done on the game's memory, without copies."
gain: "Steam Deck: 4.2 → 2.1 ms a frame, in every frame; 151 → 62 us a run on tape"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/visibility.cpp
  - runtime/src/visible.cpp
symbols: []
settings:
  - KZ_VISIBILITY_NATIVE
tests: []
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[deck-pacing]]"
depends_on:
  - "[[visible-native]]"
related:
  - "[[views-shared]]"
  - "[[quality-keep]]"
  - "[[hzb]]"
checked: 2026-12-29
---
## What it does

Branch feature/native-visibility (299597a, not pushed), merged in test/even-beat (4ad0bea). All of elf13: zones, portals, volumes, the boxes of the things, each thing's little program (level of detail, fading), the meshes; for the picture (bits 100: three lists, then elf11), the sun and lamps (bits 300: the mesh list, then elf06). Everything is read
where it lies; the task no longer copies its image into the local store (225 KB a run).

Given back before anything is written: volumes that hide what is in them, volumes with more than six sides or not sorted by level, malformed levels or trees, more than 256 volumes in view. The log names the reason.

`=2`: each run also by the translated program alone, lists and marks compared. `=3`: against the program as switched (KZ_VISIBLE, KZ_HZB). `KZ_VISIBILITY_TAPE=FILE` (with 2): the runs that differ, on tape. Neither is for timing.

## Invariants

- The last four batches of boxes go in the order of the program's buffers. Once a volume holds a thing, only volumes of that level count, and parts only of higher ones. A view beside the thing is replaced by the last in the list. Rounding toward zero; sums x, y, z, then distance.
- A native task reports each fetch in the program's order (`Hand::on_tape`), or tapes with lines that others changed judge it wrongly.
- With [[particles-before]] it reads first and asks afterwards whether the line is kept.

- **A piece is shown where the whole of it is** (`KZ_VISIBILITY_PIECES`, unset: on; 0: as the program; 3: by turns of two seconds; 3f8795d): if an opening shows the thing, each of its meshes is held against the whole view and the depth picture only, with its own real box. One outside of the whole view is still held against the openings: never fewer meshes than the program.
  The openings are laid by hand and a little smaller than the real windows: above 100 % LEVEL OF DETAIL pieces of a building vanished at their edges (upstream's issue 164). Upstream blows the pieces' boxes up; the user: "I'd rather not modify the bounding box like they have [..] there's got to be better ways of modifying the visibility code."

## Interactions

- [[views-shared]]: kept: helpers get pointers only; offered from 129 boxes on. [[hzb]]: the same test at the same two places. [[quality-keep]]: not used, walking the program where it lies reads less. [[visible-native]]: does the runs that are given back.
- [[hzb]] still hides a piece by its own box; with upstream's endless boxes it never could.

## Evidence

- Tape `tasks`, us least / first: 151 / 244 with KZ_VISIBLE, 62 / 89 now (picture 327 to 137, sun 104 to 44, lamps 30 to 9); 40 of 40 right. Some 60,000 changed runs against the translated program: 0 different.
- In the game (2026-12-29, PC): `=2` 49,152 runs in two levels: 0 differ though nothing had changed, 5 where something had. `=3`: first 10 of 16,384 different, then **0 of 16,384** (vb-3) once KZ_VIEW_SHARE's helpers cut numbers off as the SPU does (bbc0da1: a mistake of [[views-shared]], not of this).
- `=1`: second level, three views, and the canisters' explosion (vi-1, vx-1): no error, pictures as before. No gain in the lows of this PC seen.
- **Steam Deck (kv-off, kv-on, kv-on2; [data](../../docs/data/deck-pacing-2026-12-28.txt)): 4.24 to 2.06 ms of work a frame, all SPU work 21.8 to 17.5.** Missed refreshes 1, 3 and 2 on the route: no difference to be told.

- The pieces' rule: +46 to +74 meshes a picture before the depth picture (3 to 5 %), the run a little shorter (138 to 131 us). 12,100 changed runs: the program's lists in its order plus only pieces in the view. Tapes now need `KZ_VISIBILITY_PIECES=0`. Not looked at at Korovis Dam yet.

## History and pitfalls

- 2026-12-29: written by a sub-agent. The first comparison in the game showed 0.1 to 0.8 % differences: it looked at the lists after the program had started elf06, which writes over them. Under KZ_PARTICLES_BEFORE the number at +18 of a record has two values: compare stamped with stamped. Count things, not log lines.
