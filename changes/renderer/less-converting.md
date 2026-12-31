---
id: less-converting
title: "Less converting: depth to depth in one step, and the small normals from four samples"
digest: "The shadow map must keep what lies beside its cleared part: a few pixels at a shadow's edge look there. Only cleared, light came through (91 pixels)."
chapter: renderer
plain: "The game reads its own pictures in ways a PC card cannot, so they are turned into another form first. Two of these detours were avoidable: one of them turned a whole shadow map over and back for a small part of it."
gain: "0.27 ms less for the card of 5.19 in a replay at 4K, MSAA 4x, SHADOW QUALITY 4096; the picture the same to the pixel"
area: renderer
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/gpu/surface.cpp
  - runtime/src/gpu/state.cpp
  - runtime/src/gpu/shader_fp.cpp
  - runtime/src/gpu/pipeline.cpp
symbols:
  - depth_straight
  - depth_blit
  - ms_linear
settings:
  - KZ_DEPTH_STRAIGHT
  - KZ_HALVES_FOUR
tests: []
docs:
  - data/gpu-trace-2026-12-30.txt
issues:
  - "[[gpu-underused]]"
depends_on: []
related:
  - "[[fewer-batches]]"
checked: 2026-12-30
---
## What it does

- `KZ_DEPTH_STRAIGHT=1`: the engine's shadow map (C2D30000, 1024x1024) lies where its small depth picture (640x360) was, and its first clear of a frame covers only the part it uses. The rest has to come from the small picture. With SHADOW QUALITY on a number of its own the two have different scales: all 4096x4096 were turned into texels, the small picture enlarged into them, all of it turned back into depth. Now one copy from depth to depth, of that part alone. On AUTO both are one picture and there was no detour.
- `KZ_HALVES_FOUR=1`: smoke reads a small picture of the normals, each of its pixels the mean of four texels. Upstream reads the samples for it directly, with MSAA 2X only; now with 4X too, where each of the engine's two samples is the mean of two, rounded to eight bits as the converted picture had it. 8X still goes the long way.

## Invariants

- What lies in the shadow map beside the cleared part is looked at. It may not be left out, nor cleared.
- Both ways give the same picture as before, to the pixel. Compare in a replay, from its second pass on: in the first the old way starts from other memory.

## Interactions

- Pictures of the engine that share memory: `surface_prepare` decides what is taken over. Only 16-bit depth, one sample, the same format, and where the card can copy depth so (`vkGetPhysicalDeviceFormatProperties`).

## Evidence

- `rsxreplay` with three recordings (`captures/auto/level2.kzc`, `heavy.kzc`, `captures/bugs/bug_20261227_013003.kzc`, on this PC only), KZ_MSAA=4 KZ_SHADOWS=4096 at 2160 lines, together with [[fewer-batches]]: no pixel differs in passes 2 and 3; the checker with its synchronisation checks: no message. The card: 5.19 and 4.91 ms a frame (30 passes of level2).
- In the game (lc-u0, lc-u1; 1799c6f; 4K, MSAA 4x, shadows 4096, FULLSCREEN, uncapped; [[fewer-batches]] in both; one run each): standing 287 to 306 a second, turning 285 to 308; 0.1 % low standing 267 to 249, turning 200 to 212. So the mean gains and the lows do not all: the card is less often what holds a frame up [inferred].
- The suites (text, pad, mouse, renderer in nine variants) with all four switches: passed.
- On the Steam Deck nothing of it applies as it is set there: MSAA 2X and SHADOW QUALITY AUTO.
- KZ_GPU_TRACE=1 names each conversion and who asks for it (docs/RENDERER.md).

## History and pitfalls

- 2026-12-30: **rejected first: `KZ_CLEAR_NEW`**, no taking over at all, then with the whole map cleared. In the one recording that shows it 91 pixels were lighter: a dashed line of light at the edge of a shadow. Two of three recordings showed nothing.
- A replay with SHADOW QUALITY on AUTO does not have the detour and proves nothing for it: count `takes 640x360` in the trace first.
