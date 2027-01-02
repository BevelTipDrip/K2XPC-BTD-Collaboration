---
id: vertex-vram
title: "KZ_VERTEX_VRAM: vertex memory in video memory written through the PCIe BAR; the vertex ring is written in place, with no copy or barrier per batch"
digest: "vstage is then a view of vmem's ring part, not a buffer: never copy from it or destroy it. Safe only because vring space is reused after its batch retires."
chapter: renderer
plain: "Vertices written straight into video memory."
gain: "the card 2.8 → 2.4 ms a frame; shooting: 1 % low 179 → 200 fps"
area: renderer
status: active
default: mixed
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/151)
files:
  - runtime/src/gpu/vk.cpp
symbols:
  - vertex_direct
  - vk_init
  - record
settings:
  - KZ_VERTEX_VRAM
tests:
  - rsx_tests scenes
docs:
  - study-medievil-performance.md
issues:
  - "[[gpu-half-busy-uneven-frames]]"
depends_on:
  - "[[ring-vram]]"
related:
  - "[[frame-transfers]]"
checked: 2026-12-22
---
## What it does

`vmem` (the mirror of RSX local memory, 256 MB, then the vertex ring, 64 MB; one storage buffer the vertex shaders
fetch from) is made by `buffer_create_bar` in DEVICE_LOCAL | HOST_VISIBLE memory, and `vstage` becomes a view of
its ring part (`vstage.mem.map = vmem.mem.map + vmem_ring_base`): `vring_alloc` writes the vertices that the mirror
does not hold (about 10 MB a frame in the first run) straight into video memory. `record` then skips the
`vkCmdCopyBuffer` of the batch's vertex ring and its TRANSFER -> VERTEX_SHADER barrier (only the mirror's page copies,
`b.pre`, still need them). In the first run's Nsight capture, copies took ~0.6 ms a frame as compute on the graphics
engine, before the batch's draws.

## Invariants

- `vertex_direct` is set only when `buffer_create_bar` succeeded for `vmem`; otherwise `vstage` and `vmem` are made
  as before and the copy stays.
- Vertex ring space is written only after the batch that last used it has retired (`take`, `vring_tail` = the
  finished batch's `vring_end`): the same rule that made reusing `vstage` safe, now guarding the memory the draws read.
- The bytes reach the GPU without a barrier: the memory is HOST_COHERENT and every write, chores included
  (`chores_run` / `chores_wait` at the start of `record`), is done before the batch's `vkQueueSubmit`, which makes
  host writes before it visible (Vulkan, host write ordering).
- `vstage.b` is `vmem.b` then: nothing may copy from `vstage` in this mode.
- The mirror part is unchanged (pages by copy, `pre_waits`).

## Interactions

- On by itself on Windows only.
- frame-transfers: `vertex_bytes` counts the bytes written, now into VRAM.
- ring-vram: shares `buffer_create_bar` (depends on it for that function); either can be on alone.
- MediEvil's U2 (direct arena writes) is the general form, with per-page use ticks; here the ring's retire rule is
  enough because ring space is never rewritten while in use. Cost to watch: the chore threads' memcpy goes over PCIe
  (write-combined), slower than into system memory.

## Evidence

- **2026-12-26, played with from here on** ([data](../../docs/data/one-by-one-2026-12-26.txt)): the card needs 2.42 and 2.44 ms a frame, not 2.76 to 2.82. 1 % low standing 204 to 208 and 198 fps, moving 205 to 211 and 205, shooting 179 to 198 and 201 (two runs). With [[physics-first]] off as well 221, 212, 201. Renderer suite 762
  checks with it, validation too, 0 failed. Needs resizable BAR; without it nothing changes.

- Built 2026-12-22 on `feature/gpu-data-paths`. rsx_tests scenes, 292 checks, 0 failures, 0 validation errors, with
  `KZ_VERTEX_VRAM=1` alone and with `KZ_RING_VRAM=1`; the log: memory type 4, heap of 24,138 MB.
- What was to decide then: lows, frame-to-frame change, Nsight's "compute only" time and PCIe RX.

## History and pitfalls

- 2026-12-22: written after the first profiling run (vertex staging 10.2 MB a frame, copied per batch).
- 2026-12-22, **run** by the user (one launch, no visual fault reported): GPU time per frame p50 3.62 ms against 4.24-4.53 in the other three runs; frame times not better (p99 11.61, p99.9 13.28 ms; base 11.64 / 13.08). Work item gpu-half-busy-uneven-frames.
