---
id: frame-transfers
title: "KZ_TRANSFERS: one row per frame of every transfer between host memory and the GPU, and of every wait, written at the end"
digest: "Off costs one branch a flip; the byte counters always count. Every way the process ends must call kz_at_exit, or the table is lost."
chapter: measure
plain: "One line for each frame: what was sent to the card, and what was waited for."
gain: "-"
area: tooling
status: diagnostic
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/runtime.h
  - runtime/src/runtime.cpp
  - runtime/src/imports.cpp
  - runtime/src/gpu/vk.h
  - runtime/src/gpu/vk.cpp
  - runtime/src/gpu/memory.h
  - runtime/src/gpu/surface.cpp
  - runtime/src/gpu/state.cpp
symbols:
  - kz_at_exit
  - xfer_flip
  - xfer_write
  - ring_alloc
  - vring_alloc
  - mirror
  - report_wait
  - sys_process_exit
  - kz_fatal
  - stat_ring_bytes
  - stat_vring_bytes
  - stat_index_bytes
  - stat_vs_const_bytes
  - stat_fs_const_bytes
  - stat_mirror_pages
  - stat_pre_waits
  - stat_report_waits
  - stat_surface_bytes
settings:
  - KZ_TRANSFERS
  - KZ_TRANSFERS_FRAMES
tests: []
docs:
  - building-and-tools.md
issues:
  - "[[gpu-half-busy-uneven-frames]]"
depends_on: []
related: []
checked: 2026-12-22
---
## What it does

`KZ_TRANSFERS=file`: at each flip `xfer_flip` copies 28 running totals into memory (blocks of 4,096 rows); `xfer_write`
writes them once, as CSV with each frame's amounts, when the process ends. Per frame: time (QPC ns, as `KZ_FRAMES`),
draws and passes, GPU time of finished batches, the queue thread's time in `draw()`, waits for the GPU, the engine's
pixel-count waits (`report_wait`), bytes written for the GPU through the host ring (index, VS and FS constants, textures,
surfaces, mirror pages) and the vertex staging ring, read-backs, faults, pipeline stalls, and batches whose copies waited
for earlier vertex work (`pre_waits`). `KZ_TRANSFERS_FRAMES` caps the rows (200,000). Reader: `kb/tools/k2xframes.py`.

## Invariants

- Every way the process ends calls `kz_at_exit` before `TerminateProcess`: `sys_process_exit` (imports.cpp), `kz_fatal`
  (runtime.cpp), both `WM_CLOSE` paths (vk.cpp); `std::atexit` covers programs that return from main (rsxreplay).
- `xfer_write` runs once (`xfer_closed`), from any thread; it waits at most 2 s for `xfer_lock`, since `kz_fatal` may run
  on the queue thread while `xfer_flip` holds it. `xfer_flip` runs on the queue thread only.
- Off, `xfer_flip` costs its `static const bool` check. The counters count always: plain adds in `ring_alloc`,
  `vring_alloc`, `draw()`'s allocations, `mirror` and `load` (queue thread); atomics in `report_wait` (main thread).
- `ring_bytes` and `vertex_bytes` count the bytes asked for, not alignment or wrap padding. Index, constants, textures,
  surfaces and mirror pages are parts of `ring_bytes`; the rest of it is post-effect inputs and the overlays.
- The snapshot in `xfer_flip`, the CSV header and the `fprintf` list in `xfer_write` keep one order (`XCOLS`).
- `stat_pre_waits` counts a batch once, when `mirror` first sets `cur->pre_waits` for it.

## Interactions

- Reuses upstream's counters (`stat_gpu_ns`, `stat_waits`, `stat_texture_bytes`, `stat_flushes`, faults, stalls), the
  same ones the 600-frame `gpu: flip` log line prints. `gpu_ms` trails its frame by a batch or two; `draw_ms` converts
  `part[]` cycles with the run's average cycle rate.
- `kb/tools/capture/profile-session.ps1` sets it for every session, beside `KZ_FRAMES`, `KZ_TIMELINE` and Nsight.

## Evidence

- Built 2026-12-22 on branch `feature/frame-transfers` (from 1.0.7): the development build and the player package.
  Suites on it: pad 25,928, text 230, renderer 292 in all four variants, 905 + 2,724 programs; 0 failed. Not run:
  services and spurs (they run the game's code: the user's go).
- `k2xframes.py` read a synthetic table of 3,000 frames correctly (2026-12-22).
- **Run** 2026-12-22 21:43, the player build, the user's profiling session: 18,591 rows written when the game was quit
  normally (log: `transfers: 18591 frames written`). Read per frame: [run-2026-12-22-214341.txt](../../docs/data/run-2026-12-22-214341.txt)
  (work item gpu-half-busy-uneven-frames). Its cost when on was not measured separately.

## History and pitfalls

- 2026-12-22: written at the user's request ("set up the per-frame transfer table"). `pre_waits` added after the user's
  concern about the mirror: "if we are mirroring VRAM and uploading it in small packages over time, and we are
  re-uploadin the same data over and over again, that is very inneficient, and is the exact kind of pipeline draining
  behavior." Built twice wrong first: `Sleep` is not declared in state.cpp (now `std::this_thread::sleep_for`), and a
  draft declared state.cpp's own timers (`part`, `tsc0`, `ns0`) a second time.
