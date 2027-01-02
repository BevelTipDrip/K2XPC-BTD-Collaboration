---
id: hzb
title: "KZ_HZB=1: what lies behind something else is not drawn (our own HZB culling, on the depth of 2 to 3 frames ago)"
digest: "In the camera's own view only, before elf08. Older depth needs its own camera and margins: a cell, the eye's way, its age. The weapon hides only below 25 ms."
chapter: hidden
plain: "The game does not skip what stands behind a wall in the same area. Now each object is tested against the depth picture of two to three frames ago, before its commands are written."
gain: "facing a wall: 1 % low 169 → 216 fps"
area: renderer
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/153)
files:
  - runtime/src/hzb.cpp
  - runtime/src/hzb.h
  - runtime/src/gpu/farthest.cpp
  - runtime/src/gpu/glsl/farthest.frag
  - runtime/src/gpu/glsl/ms_farthest.frag
  - runtime/src/gpu/state.cpp
  - runtime/src/rsx_backend.h
  - runtime/src/visible.cpp
  - runtime/src/spurs.cpp
symbols:
  - Hide
  - camera_of
  - look_back
  - farthest_make
  - farthest_frame
  - rsx_depth_ready
  - detail_view
settings:
  - KZ_HZB
  - KZ_HZB_MOVING
  - KZ_HZB_WEAPON
  - KZ_HZB_MARGIN
  - KZ_HZB_CELLS
  - KZ_HZB_CHECK
tests:
  - "tests/rsx: farthest depths"
docs:
  - data/hzb-2026-12-25.txt
  - data/hzb-age-2026-12-28.txt
  - data/second-level-2026-12-25.txt
issues:
  - "[[hidden-objects]]"
  - "[[drawing-thread]]"
depends_on:
  - "[[visible-native]]"
related:
  - "[[draws-seen]]"
  - "[[occlusion-old-counts]]"
  - "[[particles-before]]"
checked: 2026-12-25
---
## What it does

The engine can hide only by volumes placed in a level, and the levels have none ([[hidden-objects]]). So the renderer makes a picture of the **farthest** depth of every frame and the visibility program tests each object against it.

1. **Picture** (`farthest.cpp`, `farthest.frag`): at the first draw into something else after the solid scene, the depth goes into 512 x 288, each cell the farthest of all samples under it. The card writes it to one of eight buffers in
   main memory; **nobody waits**. Its frame number is that of label E0000048, the same as in the block elf13 gets.
2. **Maps** (`hzb.cpp`, thread "depth maps"): two pyramids of five levels as near / distance: the farthest (what hides), and the nearest without the weapon (how far things in front have shifted).
3. **Camera** (`view`, called when an elf13 starts): from its six planes, only for the run that is for the picture (bits 100, no way through zones). The newest map is used with **its own** camera: 2.0 to 2.6 frames old, as the main
   thread is two frames ahead ([[frame-ahead]]).
4. **Test** (`visible.cpp`): each object of type 0 before its record is read, then each part of those left. Hidden only if every cell of its rectangle is nearer than its nearest point.

What is left out never reaches elf08, the command list, the drawing thread or the card. Shadow maps and lamps are not touched.

## Invariants

- **Margins**, each found by a fault: one cell all round (0 lets thin edges be missed); the eye's way since then times the nearness of what stands in front; where the weapon was, how far the view has turned (it goes with the view) + 4 cells.
- The weapon is drawn first with a depth range of 0 to 0.1 of its own, up to 0.28 m: it is no measure for the shift, and its rectangle is handled on its own.
- A box partly outside the old view on a side to which the view has turned counts as visible. So does everything after a jump of the camera (2 m, 45 degrees, another zoom), and with a map older than five frames.
- The planes must be a camera (through the eye, symmetric), else nothing is hidden that frame (log: "a view that is no camera").
- The test sits in our own functions only: in [[visibility-native]], and with `KZ_VISIBLE=1` in [[visible-native]] for the runs it gives back. A run that the translated program does is not tested.

- **How others do it** (read 2026-12-28): Killzone 2 itself has zones, portals and blockers placed by hand; Killzone 3 drew simplified occluders on the SPUs into a depth of the same frame (Guerrilla, SIGGRAPH 2011), so nothing is old. CryEngine reads back the last depth and
  tests on the processor, with reprojection as an option. The test here is made from the old picture's own camera, with the box where it is now: the same as reprojecting, without holes. What was outside the old view counts as visible, so what comes into view while turning is always drawn.

## Interactions

- KZ_HZB_CHECK=1: everything left out is held against the depth of **its own** frame when that arrives, and counted if it could be seen there. It costs time: not for measuring.
- KZ_VISIBLE_CHECK compares with the engine's own function: only without KZ_HZB.
- [[draws-seen]] tells how many solid draws are still hidden.

## Evidence

**The picture's age and what is hidden wrongly** ([data](../../docs/data/hzb-age-2026-12-28.txt), in `work` since e66dd85, 2026-12-28): at 237 fps 2.1 frames, 9 ms, 0.25 objects a frame; with a margin that grows with the age (`KZ_HZB_MOVING`, 5 m/s) 0.15. **At FRAME RATE 30 three frames, 100 ms, 1.35 and 0.76 to 1.28.** On a Steam Deck at 60: 2.2 frames, 36 ms. The user: "pop-in is better than the game suddenly lagging (imo)". **Nearly all of it came from the player's own weapon,** which kicks away from what it covered: with a weapon that hides nothing 2.61 to 0.06 a frame while shooting at 30, for 23 of 121 hidden objects. **But at 237 it costs:** 113 late frames in 30 s of fight against 27, in turns within one fight. So since 7276c26 the weapon hides nothing only where the picture used last was older than 25 ms (until below 20): at 237 it hides as at first (shooting 236 / 206 fps instead of 194 / 172, another fight), at 60 fps 0.09 wrong a frame, at 30 0.06. Tried and taken out: what is seen around the weapon goes on behind it (60 late against 7, 1.04 wrong at 30). The margin by age costs little: 17 late against 7. Nothing special for 30 fps is needed then (the user: "a PC that truly needs to use 30 FPS [...] likely need culling more than anyone").

[Data](../../docs/data/hzb-2026-12-25.txt). 3649cfb on 1.1.0, all our switches, level of detail 200 %, raw frames, 20 s a view, one run each.

| 1 % / 0.1 % low, longest frame | without | with |
|---|---|---|
| wall, still | 169 / 145 fps, 7.1 ms | **216 / 208, 5.2** |
| wall, swinging | 160 / 133, 8.2 | **207 / 184, 5.8** |
| wall, side steps | 157 / 136, 7.6 | **205 / 182, 5.7** |
| second level, still | 161 / 151, 6.8 | 169 / 151, 6.8 (middle 4.79 to 4.30 ms) |
| second level, swinging | 158 / 145, 7.6 | 157 / 139, 7.1: **no gain** |
| wall, still, six cores | 113 / 101 | **169 / 148** |

- Solid draws at the wall 847 to 112, second level 1,169 to 800. Of those left, 54 and 322 are still hidden ones.
- **Wrongly hidden:** 0.1 objects a frame at most, 0.3 with side steps at the wall, each for some 10 ms. Looked at by the user on 2026-12-29 (below).
- Pictures of four views alike; all suites pass.
- **Near the limit of what boxes can do** ([data](../../docs/data/second-level-2026-12-25.txt), 2): with each frame's own depth, the finest cells and no margin only 8 % more of what is left in would go (second level: 82 of 1,067 parts). The
  other hidden draws have boxes that stick out from behind something. So neither a sharper picture nor thinner margins are worth their risk.
- **What the test costs:** 0.13 ms a frame in the second level (1,700 boxes, 75 to 85 ns each), after 579efb2 (a coarser level first, eight cells at once; the same answers in 18 million boxes).
- **Verified by the user (2026-12-29), at 30 fps, the hardest case:** "I checked at 30 FPS using frame by frames of recordings with fast mouse flicks, quickly moving vehicles, and exploding level geometry, and elavator lifts; there is no visible pop-in".

## History and pitfalls

- **2026-12-31, what it lets through** ([data](../../docs/data/hidden-draws-2026-12-31.txt), with a picture on this PC): at the bridge 499 of 1,339 solid draws: 109 set into what covers them (no box finds those), 108 behind the pistol, 92 (three tanks) behind a ledge, 71 (a building) behind a wall at the edge. A tight box would find 119 with today's margins, 175 without the 5 m/s for things in front, 224 with one cell. Tried in the game: next entry.
- **2026-12-31, without the margin for movement** (same data file, last part): by turns at the bridge 3,760 draws against 3,765, at the screen 183.5 / 170.1 against 184.7 / 170.1 (1 % / 0.1 % low). It costs nothing there; do not lower `KZ_HZB_MOVING` for speed.
- **2026-12-31, boxes in pieces, tried** (`feature/hzb-pieces`, `KZ_HZB_PIECES`, this PC only): a box that is not hidden as a whole cut in two up to three times, each piece with its own rectangle and nearest corner. Second level: 39 more of 1,903 hidden, no fewer draws. In the user's balcony view 482 of 1,339 solid draws are covered although this is on ([data](../../docs/data/long-ticks-2026-12-31.txt), 14, 15); at the bridge with route `balcony` no gain either (179.0 / 162.0 against 180.0 / 169.6). Not worth more.

- **2026-12-30, a cheaper picture, tried and rejected** (`feature/lighter-depth-picture`, this PC only; [data](../../docs/data/gpu-depth-picture-2026-12-30.txt)): one sample of each pixel instead of all four (`KZ_HZB_ONE`) comes out too near in some 0.1 % of the cells, through gaps thinner than a pixel, and the margin of one cell does not cover it; it gained 2 frames a second of 306. No batch of its own after the picture (`KZ_HZB_SUBMIT=0`): no gain, and the picture a quarter of a frame older. All samples count, and the batch stays.
- **2026-12-28, open, from the upstream author:** the margins know how the camera has moved, not a door, a vehicle or a wall that falls: what was behind it stays hidden until a newer depth picture comes, at most 5 frames: 21 ms at 237 fps, 167 at 30. To do: an age in ms. Upstream wants it as an option, off.
- 2026-12-25: proposed after [[hidden-objects]], the user: "We should be able to implement our own HZBocclusion using depth buffers. Ideally we only need to run a single frame behind, and the GPU just hands it over at the end of the frame
  or some other convenient time." Built the same day.
- **One frame behind** is not possible while the main thread is two ahead: elf13 of frame n runs before frame n-1 is drawn. It would need KZ_FRAMES_AHEAD=1 (costs lows) or drawing the big things of the same frame first.
- **Uneven draws while turning:** p99 133 from frame to frame, not 25: what is hidden anyway is drawn or not as the depth is 2 or 3 frames old. Perhaps why the second level gains nothing while swinging [inferred].
- The cheaper test gained little (elf13 0.95 to 0.93 ms a frame): the cells were not what cost time. Timed only afterwards; time the pieces first.
- A crash with it on came from [[particles-before]], not from here.
- The check first counted what was outside the screen as wrongly hidden.
- **2026-12-28, next:** what has moved since the depth picture hides nothing where it was (the user's idea: soldiers, vehicles, breakable walls "invisible" to the culling; by movement instead of by kind, as a wall that stands should go on hiding). To check first: is an object known again from frame to frame, and do soldiers, vehicles and doors come through elf13's list. Test: a drop ship that crosses the view near the mounted gun, recorded as route `dropship` by the user (branch `test/moving`, `k2xplay.py --save`).
- **2026-12-28, what has moved, tried and left out for now** (`feature/moved-hides`, this PC only; [data](../../docs/data/hzb-age-2026-12-28.txt)): objects are known again by their record's address, solid ones by bit 400, and the cells where something was can be opened. The first form took a third of the hidden things away while standing, as flags in the wind counted as moved; with both sides of the box going the same way nothing is lost, but nothing is gained either. Boxes go on 15 times a second while the picture moves in every frame, so a box can be half a step (up to some 4 m with the aircraft) away from what is drawn; at the beach that hid one thing wrongly in 10,499 frames. Decided when the drop ship has been recorded.
