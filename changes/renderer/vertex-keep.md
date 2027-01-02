---
id: vertex-keep
title: "KZ_VERTEX_KEEP: the level's geometry stays in video memory until it changes; a range drawn twice in a batch is sent once"
digest: "Works, saves next to nothing in a light view. Shared memory may be protected only while it has one address; a second mapping must end that first."
chapter: renderer
plain: "The level's geometry never changes but was sent to the card in every frame. With this it stays there."
gain: "nothing in light views; in heavy ones, on top of index-keep: 1 % low 196 → 205 fps, the card 3.4 → 3.1 ms a frame"
area: renderer
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/151)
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

- **2026-12-26, in a heavy view it pays** (2,500 draws; [data](../../docs/data/index-keep-2026-12-26.txt)): with [[index-keep]] 1 % low 193 and 199 to 206 and 205 fps while the camera moves, vertices 12.5 to 8.0 MB a frame, the card 3.4 to 3.1 ms. In the set we play since.

- **Before**, from the logs of split-fixed and fight: draw() takes 2.7 to 3.1 ms a frame in the smoky view (vertices 0.50 to
  0.75, textures 0.55 to 0.63), 1.7 to 2.0 in light ones (vertices 0.30 to 0.37).
- rsx_tests: 337 checks (45 new, "kept vertices"), 0 failed, 0 validation errors, with the switch off, 1, 2, and 2 with
  `KZ_VERTEX_VRAM`, `KZ_RING_VRAM`, `KZ_CHORES=0`, `KZ_CHORE_CHECK=1`. Three mistakes put in on purpose were caught.
- `count_views` and the call before a second mapping, on real mappings of Windows: 0 wrong (a test of its own, not in the repo).
- **Run by the user 2026-12-23 02:39** at 2, a light view, no fault reported ([data](../../docs/data/light-2026-12-23.txt)). Frames of 600 to 850
  draws, beside the two runs without it:
  - ranges sent 239 a frame (760, 687), 4.6 MB (6.8, 6.5); 418 ranges and 1.45 MB drawn from what the card had; no page sent again in
    these frames, no range refused (hot, busy), 0.22 write faults a frame (0.31, 0.16).
  - put-off copies 0.127 ms a frame (0.235, 0.186); textures read to look for changes 0.03 MB (0.57, 0.58).
  - **draw() 1.85 us a draw (1.90, 1.83): no gain on the queue thread**; the card 3.05 ms (3.27, 3.14), with fewer draws.
  - Range twice in a batch: 6 a frame here; it may be more in heavy views.
- So: right, but not worth much by itself. Heavy views not measured.

## History and pitfalls

- **2026-12-28, open, found by the upstream author by reading:** `section_unmap` clears `alone` after the unmap: a renderer that protects the page in between stops the game (`protect`: "cannot change the protection"). To do: `view_gone` and the discard before the unmap.
- 2026-12-23: built on branch `feature/vertex-keep`, from `feature/ray-split`.
- What the SPU jobs write stays as it is: to know that it did not change, all of it would have to be read.
- **2026-12-28, unmapping put right** (`fix/freeze-and-unmap` 0be066a, this PC only): the mark "has one address, may be protected" goes and what is protected is let go of before the memory is unmapped, not after. A renderer in between would have ended in "cannot change the protection". Never seen; read in the code by the upstream author. Ordinary memory (VirtualFree, then rsx_discard) still has that order, as upstream.
- 2026-12-28, 13:17: the correction is in `work` since 7ef59d8.
