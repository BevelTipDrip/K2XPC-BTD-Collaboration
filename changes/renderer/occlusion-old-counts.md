---
id: occlusion-old-counts
title: "KZ_OCCLUSION: 1 the card does not stop for conditional lights, 2 also no label and no thread waits for a pixel count; the engine reads the one of two frames before"
digest: "The engine keeps a count's place for even and odd frames apart: unwritten, it holds the count of two frames ago. backend_sync must still bring all counts home."
chapter: waits
plain: "The card stopped about eight times a frame to decide by a pixel count whether a light is drawn. With this it uses the counts of two frames ago, or draws the light anyway."
gain: "none shown"
area: renderer
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/gpu/state.cpp
  - runtime/src/audit.h
symbols:
  - report_wait
  - deliver
  - deliver_count
  - conditional
  - report
  - backend_sync
settings:
  - KZ_OCCLUSION
tests:
  - rsx_tests scenes
docs:
  - study-medievil-performance.md
issues:
  - "[[occlusion-query-latency]]"
  - "[[gpu-half-busy-uneven-frames]]"
depends_on: []
related:
  - "[[wait-audit]]"
  - "[[early-block-labels]]"
checked: 2026-12-23
---
## What it does

The user, 2026-12-23: "toggling occlusion queries before uploads is probably a wise choicr, because we know it's stalling
the render pipeline"; and 2026-12-22: "hide the latency of the PCI-E bus by using older data". Three waits hang on a pixel
count: the card stops about 8 times a frame for lights drawn only if their volume has pixels (`conditional`), labels
queue behind counts (`releases`), the main thread spins in `report_wait` (hook 4FAA0). Level 1 draws such lights always;
level 2 puts reports in a queue of their own (`counts`) and never waits for them.

## Invariants

- Level 2: a count is written when it arrives (`deliver_count`), in order; until then its place holds the count of two
  frames before (4FAA0: number + 1027 for odd frames, times 16). Whether a number stays with one object from frame to
  frame is not known: MediEvil's older results under the wrong keys hid the player and the ground.
- `backend_sync` waits for all counts at every level.
- Batches are still sent when only counts are pending (`backend_tick`, `draw`).

## Interactions

- early-block-labels: level 2 releases all labels early, not only that one.
- wait-audit: OLD_READ (reads of an older count), OLD_WRONG (visible / hidden changed when the new one came).

## Evidence

- Built 2026-12-23 on `feature/occlusion-old-counts`. rsx_tests scenes: 292 checks, 0 failures at 0; at 1 and 2 only the
  three that demand that a hidden thing is not drawn fail, 0 validation errors.
- Run by the user 2026-12-23, one run each at one spot ([data](../../docs/data/occ-2026-12-23.txt)): both levels did what they
  say (no stops for lights; 20 labels a frame at once). 1 % lows 92.7 / 94.4 / 102.9 fps at 0 / 1 / 2, but an earlier run
  without it had 101.8: a gain is not shown. The user: "I believe 1/2 was better, but [...] it's not the limiting factor".

## History and pitfalls

- Not shown: that a light drawn without any pixel in its volume marks nothing. To look for: lights where none belong.
