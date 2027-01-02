---
id: newest-count
title: "KZ_NEWEST_COUNT: the main thread takes the newest pixel count of a light that is there, and does not wait"
digest: "The wait was the port's, not the game's. A light keeps its number for life, so its other place holds the frame before. Compare by turns within one fight only."
chapter: waits
plain: "For each light the processor asks the graphics card how much of it can be seen. After a heavy tick it stood still until the answer came; now it takes the newest answer it has."
gain: "Firing a machine gun, without the extra frame of delay: 0.1 % low 129 to 174 and 123 to 151 fps, long frames 2.6 to 0.9 a second"
area: renderer
status: active
default: on
origin: ours
upstream: accepted 1.1.3
files:
  - runtime/src/gcm.cpp
  - runtime/src/gcm.h
  - runtime/src/gpu/state.cpp
symbols:
  - sub_0004FAA0
  - rsx_report_due
settings:
  - KZ_NEWEST_COUNT
tests: []
docs:
  - data/machine-gun-2026-12-27.txt
issues:
  - occlusion-query-latency
depends_on: []
related:
  - occlusion-old-counts
  - frames-ahead
checked: 2026-12-27
---
## What it does

`sub_4FAA0` (an object, its number) reads how many pixels were visible; the engine makes a share from 0 to 1 of it (sub_52EAB8) for the brightness of a light (sub_4508A0). The game's function only reads. That was safe on the console, as the engine waited
once a frame for the card to finish the one before. The port took that wait away (early labels) and upstream put one for the single count here (`rsx_report_wait`).

Each number has two places, 1027 apart, for even and odd frames. If this frame's count is still to come, the other place is read, which has the frame before's; if that is still to come as well, this place still holds the one before that.
0: waits, as before. 2: both in turns of two seconds (`tools/k2xturns.py`).

## Invariants

- A number belongs to one object as long as it lives: taken in 4F930, which empties both places, given back in 4F9B8. So the other place is never another light's.
- `deliver_count` writes the count first, then takes the report off `report_pending`: whoever sees nothing pending sees the count.

## Interactions

- [[frames-ahead]] hides most of the same wait, for a frame of delay. With both there is little left to gain (long frames 1.4 to 0.8 a second, measured with the first form).
- [[occlusion-old-counts]] at 2 does more: it also draws every light whatever its count, and holds no label back.
- What the card decides by itself (is a light drawn at all, and its shadow map) is not touched.

## Evidence

[Data](../../docs/data/machine-gun-2026-12-27.txt): the user's place, a machine gun held on a building, enemies firing back. Two runs, each with the wait on and off in turns: 1 % low 179 to 208 and 180 to 190 fps, 0.1 % low 129 to 174 and 123 to 151, long
frames (over 5.5 ms) 2.4 to 0.4 and 2.7 to 1.4 a second. Suites (renderer, pad, text, SPURS): none failed. Pictures of a still view do not flicker.
**Looked at by the user** (2026-12-27, lamps, fires, muzzle flashes, after playing): "They looked correct to me".

## History and pitfalls

- 2026-12-22: the user suspected waits of this kind from the first day, and named MediEvil's way: older results.
- 2026-12-23: tried as `KZ_OCCLUSION=2`, compared run against run, no gain seen. Two runs of one fight differ by 50 to 453 long frames with the same settings.
- 2026-12-27: found again in the user's recording. The first form read what stood in the place itself, two frames older; **the user: "Can we make it so it doesn't wait, but it just takes whatever the newest available result is?"** That is this one.
