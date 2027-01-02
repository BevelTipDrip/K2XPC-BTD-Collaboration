---
id: index-keep
title: "KZ_INDEX_KEEP=1: index lists stay in video memory until the game changes them"
digest: "The key is all that shapes a list; its pages' sum is taken before it is read. Never write a half the card still reads. On six cores moving costs 5 %."
chapter: renderer
plain: "The lists that say which corners make which triangle never change, but in every frame all 1.8 million of them were read, converted and sent to the card again. Now the finished lists stay on the card."
gain: "with vertex-keep, moving the camera: 1 % low 179 → 205 fps; shooting: 174 → 195 fps; on six cores better while shooting, 5 % worse while moving"
area: renderer
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/151)
files:
  - runtime/src/gpu/indices.h
  - runtime/src/gpu/indices.cpp
  - runtime/src/gpu/state.cpp
  - runtime/src/gpu/vk.cpp
  - runtime/src/rsx_main.cpp
symbols:
  - indices_kept
  - indices_keep
  - indices_closing
  - kept_indices
settings:
  - KZ_INDEX_KEEP
  - KZ_INDEX_CHECK
tests:
  - tests/rsx (scenes with KZ_INDEX_KEEP=1)
docs:
  - data/index-keep-2026-12-26.txt
issues:
  - "[[drawing-thread]]"
depends_on: []
related:
  - "[[vertex-keep]]"
  - "[[ring-vram]]"
checked: 2026-12-26
---
## What it does

For each indexed draw the renderer read the list, turned its bytes round, looked for the lowest and highest index, cut out the restart index, and wrote the result into the ring in system memory, from where the card fetched it over PCIe. In a heavy
view that is 1.8 million indices and 3.9 MB a frame. With the switch the finished list is copied to a buffer in video memory the second time a frame asks for it, together with what was found out (lowest, highest, count, kind of triangles). From then
on the draw uses that, as long as the pages it came from have not been written to (`watch.h`).

## Invariants

- **The key is all that shapes the result:** address, count, width, restart index and whether it is on, base index, kind of primitive. Leave one out and a wrong list is drawn.
- **The pages' sum is taken before the list is read** (`indices_kept` on a miss): a write from then on shows.
- **Nothing is written where the card may still read.** The buffer has two halves; a half begins anew only when the card has finished the last batch that used it, and all lists in it are forgotten then (`turn`).
- Stored relative to the lowest index. Draws with divided vertex streams need the true ones: those go the old way.
- Shared memory (30000000 on, where the level lies) is protected only while it has one address: as for [[vertex-keep]], `section_second` ends that before a second one comes. Without it 1 % of the lists were found again, with it 96 %.
- A table of fixed size: one that grows does so in the middle of a draw ([[program-table]]).

## Interactions

- **[[vertex-keep]]** (`KZ_VERTEX_KEEP=2`): does the same for the level's vertices, 12.5 to 8.0 MB a frame. In light views it had shown nothing and was set aside; in views of 2,500 draws it adds as much again.
- The F9 recorder still gets the memory of each list (`guest_read` on a hit too).

## Evidence

[Data](../../docs/data/index-keep-2026-12-26.txt). `KZ_INDEX_CHECK=1` (each list used again is also made anew and compared, with a sum over its indices): 18 million at the second level, none wrong. 7 MB kept. Views of over 2,300 draws: draw() 3.24 to
2.56 ms, the card 3.7 to 3.4 ms, 3.0 to 3.1 with the vertices.

| 1 % / 0.1 % low, before the limiter | without | lists | lists and vertices |
|---|---|---|---|
| moving the camera, two runs | 177, 181 / 161, 167 fps | 193, 199 / 174, 174 | **206, 205 / 179, 186** |
| shooting, one run | 174 / 155 | | **195 / 179** |
| six cores, standing, two runs | 151, 161 / 134, 149 | | 148, 150 / 140, 138 |
| six cores, moving, five runs | 149, 148, 160, 157, 157 / 129, 132, 138, 140, 139 | | 141, 154, 153, 148, 145 / 124, 138, 133, 134, 130 |
| six cores, shooting, three runs | 201, 201, 210 / 176, 175, 191 | | **214, 213, 213 / 204, 198, 196** |

**On six cores it is a trade:** shooting gains 5 %, moving loses 5 % (worse in four of five pairs). The workers set the pace there; the main thread waits longer for the draw lists (0.6 to 1.0 ms) and has less time in hand [inferred]. Standing on eight cores: at the limiter either way.

## History and pitfalls

- 2026-12-26: the plan was helper threads that prepare draws ahead, as in MediEvil's port. Counted first what changes from one draw to the next: the same lists every frame. A draw costs 1.25 us here; handing it to another thread and back would
  have eaten much of the gain, and leaving work out needs no order to be kept.
- What is left of draw(), 1.0 us each: textures, state and programs, which upstream remembers already. The render targets are the same as in the draw before in 97 % and are looked up anew each time: some 0.15 ms a frame, not done.
