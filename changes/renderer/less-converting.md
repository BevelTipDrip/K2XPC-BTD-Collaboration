---
id: less-converting
title: "Less converting: depth to depth in one step, normals and colour grading from four samples, a new scene takes nothing over"
digest: "Keep what lies beside the shadow map's cleared part (91 pixels). A mean of two samples: an exact half rounds DOWN. Replays need KZ_PROGRAMS to prove it."
chapter: renderer
plain: "The game reads its own pictures in ways a PC card cannot, so they are turned into another form first. Four of these detours were avoidable: a whole shadow map turned over and back for a small part of it, and the lit picture turned over, copied and turned back for one draw of the colour grading."
gain: "a replay at 4K, MSAA 4x: 0.27 ms less of 5.19, then 0.85 of 6.08; at VRR 237 the card 79 → 71 % busy; the picture the same to the pixel"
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
  - grading_source
  - surface_replaced
  - scene_way
settings:
  - KZ_DEPTH_STRAIGHT
  - KZ_HALVES_FOUR
  - KZ_GRADING_FOUR
  - KZ_SCENE_NEW
tests: []
docs:
  - data/gpu-trace-2026-12-30.txt
  - data/gpu-light-picture-2026-12-30.txt
  - data/user-session-2026-12-31.txt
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

- `KZ_GRADING_FOUR=1` (release/btd-0.1 since 0e9cf6d, on by default since 491d8bc, 2026-12-30): the colour grading is one draw over the lit picture (C1E30000) through a view with a texel for each of the engine's two samples. Upstream lets it read the samples themselves with MSAA 2X; now with 4X too, each texel the mean of two samples. Gone: one conversion and one copy of 7680x2160 a frame.
- `KZ_SCENE_NEW=1` (the same): once a scene's depth and stencil have been cleared whole, the first draw into its four pictures takes nothing over from what lay in the same memory (the finished picture of the frame before, the effects' small ones). With MSAA 2X as well, so on the Deck too. `2` is a check: they begin in magenta.

## Invariants

- What lies in the shadow map beside the cleared part is looked at. It may not be left out, nor cleared.
- Both ways give the same picture as before, to the pixel. Compare in a replay, from its second pass on: in the first the old way starts from other memory.
- The mean of two samples as eight bits: an exact half goes DOWN, as an RTX 4090 writes the converted picture (`samples()` in shader_fp.cpp). Half to even: 126,000 pixels off by up to 3, the grading makes more of it. Other cards may round otherwise: a step of one there [inferred].
- KZ_SCENE_NEW leaves what stands in the pictures: where the engine draws nothing, the scene of the frame before would show, not black. Not seen anywhere so far.

## Interactions

- Pictures of the engine that share memory: `surface_prepare` decides what is taken over. Only 16-bit depth, one sample, the same format, and where the card can copy depth so (`vkGetPhysicalDeviceFormatProperties`).

## Evidence

- `rsxreplay` with three recordings (`captures/auto/level2.kzc`, `heavy.kzc`, `captures/bugs/bug_20261227_013003.kzc`, on this PC only), KZ_MSAA=4 KZ_SHADOWS=4096 at 2160 lines, together with [[fewer-batches]]: no pixel differs in passes 2 and 3; the checker with its synchronisation checks: no message. The card: 5.19 and 4.91 ms a frame (30 passes of level2).
- In the game (lc-u0, lc-u1; 1799c6f; 4K, MSAA 4x, shadows 4096, FULLSCREEN, uncapped; [[fewer-batches]] in both; one run each): standing 287 to 306 a second, turning 285 to 308; 0.1 % low standing 267 to 249, turning 200 to 212. So the mean gains and the lows do not all: the card is less often what holds a frame up [inferred].
- The suites (text, pad, mouse, renderer in nine variants) with all four switches: passed.
- On the Steam Deck (MSAA 2X, SHADOW QUALITY AUTO) only KZ_SCENE_NEW applies: pictures off by more than 0.5 ms 13 to 4 standing and 22 to 10 turning, of 1,181; no refresh missed with or without; one run each.
- KZ_GPU_TRACE=1 names each conversion and who asks for it (docs/RENDERER.md).
- **Grading and new scene** ([data](../../docs/data/gpu-light-picture-2026-12-30.txt)): no pixel differs in the three recordings at MSAA off, 2X, 4X and 8X, at 4X also with the magenta; 0 magenta pixels in 30 pictures from five saves in the game. Uncapped in the heavy view 304 to 317 a second standing, 305 to 325 turning (0.1 % low 246 to 215 and 191 to 186: the processor is the limit there now). At VRR 237 on the recorded route locked as before, the card 79 to 71 % busy, 350 to 318 W. Suites passed. One run each. **Played by the user on the desktop, 2026-12-31** ([data](../../docs/data/user-session-2026-12-31.txt)): "I was able to completely max out the settings and still consistently hold 1% and .1% lows near the cap."

## History and pitfalls

- 2026-12-30: **a replay without the game's list of programs proves nothing for what goes by a program's number**: the grading's shortcut never took hold, and the pictures were alike for that reason. Set `KZ_PROGRAMS=<package>/game/shaders/programs.bin`, and look in KZ_GPU_PASSES whether the conversion is gone.
- 2026-12-30: left as it is: the lights read the picture's alpha while they add to its colours, so all of it is converted once a frame (0.38 ms in the replay, some 0.2 in the game). A picture of the alpha alone would save perhaps half [inferred].

- 2026-12-30: **rejected first: `KZ_CLEAR_NEW`**, no taking over at all, then with the whole map cleared. In the one recording that shows it 91 pixels were lighter: a dashed line of light at the edge of a shadow. Two of three recordings showed nothing.
- A replay with SHADOW QUALITY on AUTO does not have the detour and proves nothing for it: count `takes 640x360` in the trace first.
