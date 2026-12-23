---
id: vertex-keep
title: "KZ_VERTEX_KEEP: the level's geometry stays in video memory until it changes; a range drawn twice in a batch is sent once"
digest: "Shared memory may be write-protected only while it has one address (section_alone); a second mapping must end the protection before it can be written through."
area: renderer
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/gpu/state.cpp
  - runtime/src/gpu/vk.cpp
  - runtime/src/gpu/vk.h
  - runtime/src/gpu/watch.cpp
  - runtime/src/gpu/watch.h
  - runtime/src/runtime.cpp
  - runtime/src/runtime.h
  - runtime/src/rsx_main.cpp
  - runtime/src/savedata.cpp
symbols:
  - mirror
  - sent_find
  - section_alone
  - count_views
  - watch_open
  - vertex_keep
  - vmem_main_base
settings:
  - KZ_VERTEX_KEEP
tests:
  - rsx_tests scenes
docs:
  - study-medievil-performance.md
issues:
  - "[[gpu-half-busy-uneven-frames]]"
depends_on: []
related:
  - "[[vertex-vram]]"
  - "[[wait-audit]]"
checked: 2026-12-23
---
## What it does

Vertices from main memory were copied for every draw, changed or not. By address (hashed frames of two runs):

| | MB a frame | ranges a frame | unchanged |
|---|---|---|---|
| shared memory, 324xxxxx to 361xxxxx: the level's geometry | 2.1 / 2.6 | 1,011 / 1,185 | 100 % |
| 203xxxxx to 217xxxxx: written by the SPU jobs each frame | 6.0 / 9.7 | 669 / 906 | 42 / 48 % |

- `KZ_VERTEX_KEEP=1`: the first kind stays in video memory. `vmem` gets 256 MB more behind the vertex ring, a mirror of
  30000000 to 40000000 page by page, like the one of the RSX's own memory. A page is sent again when it was written (write
  protection, watch.cpp) **and** its content differs (hash).
- `=2`: also, a range of 192 bytes or more that is drawn again in the same batch uses the first copy (0.1 to 1.2 MB a frame).
- **Side effect**: textures in that memory are protected too, so they are no longer read at every use to see whether they
  changed.

Upstream never protected shared memory, because one object can be mapped at several addresses and protection covers only one
(the engine maps a ring of 64 KB blocks twice). The runtime now counts the mappings (`count_views`).

## Invariants

- Memory with two addresses, or mapped read-only, is never protected. `section_map` counts the new view and calls
  `section_second` (`watch_open`) **before** it maps: afterwards a write through the new address would go unseen.
- A page's sum is taken from the copy that is sent, not from guest memory: that may be written in between.
- The generation of a page is read before its content (as before): a later write is seen the next time.
- A page that changed and is used by a draw of this batch already: the range goes through the ring (`UP_VERTEX_BUSY`).
- The second copy may be left out only within one batch and with no `chores_settle` between: the put-off copies of a batch are
  made together, so both would read the same.
- The kernel cannot write to protected pages (no fault is raised): reads of files go through a buffer (fs.cpp did, savedata.cpp
  does now).

## Interactions

- vertex-vram, ring-vram: work together (tested).
- wait-audit: counters CHORE_NS (all put-off copies, time), VERTEX_KEPT, VERTEX_AGAIN, TEXTURE_CHECK; UP_VERTEX_* are what is
  still sent. The game's log has the time of the vertex stage every 600 frames (`us per frame in draw()`).

## Evidence

- **Before**, from the logs of split-fixed and fight: draw() takes 2.7 to 3.1 ms a frame in the smoky view (vertices 0.50 to
  0.75, textures 0.55 to 0.63), 1.7 to 2.0 in light ones (vertices 0.30 to 0.37).
- rsx_tests: 337 checks (45 new, "kept vertices"), 0 failed, 0 validation errors, with the switch off, 1, 2, and 2 with
  `KZ_VERTEX_VRAM`, `KZ_RING_VRAM`, `KZ_CHORES=0`, `KZ_CHORE_CHECK=1`. Three mistakes put in on purpose were caught.
- `count_views` and the call before a second mapping, on real mappings of Windows: 0 wrong (a test of its own, not in the repo).
- **Not run in the game yet.** What to look at: the vertex stage, CHORE_NS, write faults, lows. Expected: some tenths of a
  millisecond of the queue's and the recorder's time; not the swings.

## History and pitfalls

- 2026-12-23: built on branch `feature/vertex-keep`, from `feature/ray-split`.
- What the SPU jobs write stays as it is: to know that it did not change, all of it would have to be read.
