---
id: ring-vram
title: "KZ_RING_VRAM: the index and constant ring in video memory written through the PCIe BAR, so draws read VRAM, not system memory"
digest: "With it on the ring is write-combined over PCIe: never read it through r.p (copy_texels un-swizzles aside). Needs resizable BAR, else falls back."
chapter: renderer
plain: "Index and constant data written straight into video memory."
gain: "none proven: one launch, within what one run differs in itself"
area: renderer
status: active
default: off
origin: ours
upstream: no
files:
  - runtime/src/gpu/vk.cpp
  - runtime/src/gpu/vk.h
  - runtime/src/gpu/texture.cpp
symbols:
  - buffer_create_bar
  - vk_init
  - copy_texels
settings:
  - KZ_RING_VRAM
tests:
  - rsx_tests scenes
docs:
  - study-medievil-performance.md
issues:
  - "[[gpu-half-busy-uneven-frames]]"
depends_on: []
related:
  - "[[vertex-vram]]"
  - "[[frame-transfers]]"
checked: 2026-12-22
---
## What it does

The host ring (`ring`, 192 MB: every draw's indices and vertex / fragment constants, which the draws read in place,
and the staging of textures, surfaces, mirror pages and the overlays) is made by `buffer_create_bar` in a memory type
that is DEVICE_LOCAL | HOST_VISIBLE | HOST_COHERENT, instead of the first HOST_VISIBLE | HOST_COHERENT type (system
memory on this PC: vulkaninfo type 2). The CPU's writes cross PCIe as it makes them; the GPU reads its own memory
while it draws and copies. An experiment for work item gpu-half-busy-uneven-frames (the user: "The GPU reading Index
and constant data over PCI-E is another big candidate").

## Invariants

- `buffer_create_bar` takes a type only in a heap of at least 2 GB (resizable BAR on), not lazily allocated,
  protected or AMD device-coherent / uncached; otherwise it logs "stays in system memory" and `vk_init` makes the
  ring as before. The log says which type and heap were taken.
- Nothing reads the ring through its mapping: write-combined memory read over PCIe is very slow. `copy_texels`
  (swizzled, into the host side) un-swizzles into a thread-local buffer and writes the ring once; before, it
  byte-swapped in place, which read the ring (slow from system memory too). New writers of `ring_alloc` memory must
  only write.
- Off, nothing changes but `copy_texels`'s scratch buffer for swizzled surface loads.

## Interactions

- frame-transfers: `ring_bytes` and its parts still count the bytes written; with this on they go to VRAM.
- vertex-vram: the same for vertex memory; the two can be on together (tested in rsx_tests).
- MediEvil's stream buffer for small read-only data lives in ReBAR VRAM the same way (study, part 3). Cost to watch:
  CPU writes over PCIe are slower than into system memory (MediEvil measured 4.9-7.7 GB/s into Vulkan memory), and
  the queue thread writes the indices and constants itself: its `draw()` time may grow.

## Evidence

- Built 2026-12-22 on `feature/gpu-data-paths`. rsx_tests scenes, 292 checks, 0 failures, 0 validation errors, with
  it off, with `KZ_RING_VRAM=1`, and with both switches; the log there: memory type 4, heap of 24,138 MB.
- What was to decide (one launch each, the same spot): lows and frame-to-frame change
  (`k2xframes.py`), `draw_ms`, and Nsight's PCIe RX while drawing (`k2xnsys.py`).

## History and pitfalls

- 2026-12-22: written after the first profiling run: the GPU read ~20 MB a frame over PCIe, ~80 % of it while drawing.
- 2026-12-22, **run** by the user (one launch, no visual fault reported): p99 / p99.9 10.95 / 12.90 ms against the base run's 11.64 / 13.08: within the spread inside a run, not a proven gain. Work item gpu-half-busy-uneven-frames.
