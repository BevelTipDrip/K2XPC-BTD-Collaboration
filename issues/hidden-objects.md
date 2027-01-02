---
id: hidden-objects
kind: issue
title: "Up to 93 % of the solid scene is drawn behind something else: the game hides nothing by what stands in front"
state: open
priority: medium
opened: 2026-12-25
updated: 2027-01-02
cards:
  - "[[hzb]]"
  - "[[draws-seen]]"
  - "[[visible-native]]"
  - "[[occlusion-old-counts]]"
issues:
  - "[[gpu-starved]]"
  - "[[drawing-thread]]"
  - "[[occlusion-query-latency]]"
docs:
  - data/hidden-draws-2026-12-25.txt
  - data/hzb-2026-12-25.txt
  - data/second-level-2026-12-25.txt
  - study-medievil-performance.md
---
## Now (2027-01-02): done for what the eye sees; shadows are left

- **[[hzb]] is on by itself in our releases.** The user on the result: "Incredible, this was a huge leap in performance." Verified by them on 2026-12-29 at 30 fps, the hardest case (the card has it word for word).
- **Left: casters whose shadow nobody sees.** Looked at on 2026-12-25 and not built: with no caster at all the wall gained nothing standing and some 19 fps (1 % low) swinging, the second level some 12. How it could be asked: below.
- **Not looked at:** something large, near and fast ([data](../docs/data/hzb-age-2026-12-28.txt), route `dropship`); the rule for pieces of buildings at Korovis Dam ([[visibility-native]]).
- Two of the 231 level files do have volumes that hide what is in them, Blood Meridian among them: native since 2027-01-01 ([[visibility-native]]).

## Before (2026-12-25, 06:50)

**Built: [[hzb]] (`KZ_HZB=1`), in `work` and in the play command.** At the wall 1 % low 169 to 216 fps, 0.1 % 145 to 208, half of all draws gone; at the start of the second level little, and nothing while swinging. The user had not played it yet then; their word on it is below.

**Is the engine's own culling broken in the port?** (the user: "it would make more sense if the implementation was broken") No sign of it. The visibility program has the code for hidden volumes ("Occluder"), but the levels hold none: 2 of 231
level files on the disc name the type (mp_level_06, blood_meridian), and the program is given an empty list in the three levels looked at. **Corrected the same day: portals do work.** At the start of the second level the camera's run has 27 views through openings between 14 volumes; "one zone each, so portals hide nothing" was wrong.

The user on the result: "Incredible, this was a huge leap in performance."

**Shadow maps: looked at with the user's go, not built** ([data](../docs/data/second-level-2026-12-25.txt), 1). With no caster at all the wall gains nothing standing and some 19 fps (1 % low) swinging, the second level some 12; the shadow lists are 0.2 to 0.3 ms more in long frames than in others,
and the game already leaves out casters whose shadow misses the view. What was planned:

**Shadow maps** (the user: "It could be shadows that aren't in the player's view are also being drawn"): 700 to 800 draws a frame in heavy views, at the wall now most of what is left. Not measured yet how many of
them throw a shadow that is seen.

- **Not with the camera's depth directly** (the user: "I don't think shadows can use the HZB data directly, because their visibility state is a lot less clear, I think the same goes for lighting. I believe lighting in this game is done in
  screen space. Engines usually have their own culling pass for stuff like shadows."). Right: what is hidden from the eye can throw a shadow that is seen.
- **The game has such a pass:** elf13 runs a second time with the shadow maps' views (the sun's three steps, lamps) and leaves out what is outside each. It does not ask whether the shadow falls on anything that is seen.
- Lighting is deferred, in screen space, as the user says (upstream's `docs\GRAPHICS.md`, passes): the sun with its steps, then spot and omni lights.
- **What could be asked:** take the points that are seen (the 512 x 288 depth), turn them into the light's view, and mark the places of the shadow map that will be read, with the farthest point at each. An object that covers no marked place, or
  lies behind all points there, throws no shadow that is seen. The same for a whole lamp: one that reaches no seen point needs no shadow map.
- **Risk:** the depth is 2 to 3 frames old; what the camera has just turned to has no points yet, so its shadows would come late. Those places have to count as marked.
- **At most:** upstream switched all shadows off: 8 % more fps at 720p, 13 % at 2160p (`docs\STATUS.md`, RTX 3080 and i7-13700KF, averages). The card needs only 0.13 ms to draw the maps, so the gain is on the processor's side.

## How it was found (2026-12-25)

The user, after a play test: "It seemed like looking in a particular direction was much much much heavier, while not having substantially more going on. I think there's a larger area of the level behind the direction I was looking, I am
wondering if Occlusion culling isn't actually working? that could potentially add hundreds on hundreds of draws in this game."

**Measured: so it is** ([data](../docs/data/hidden-draws-2026-12-25.txt), [[draws-seen]]), level of detail 200 %:

| View | solid draws | hidden | of all corners | other draws: shadow maps, over the scene |
|---|---|---|---|---|
| last checkpoint of the play test, a wall in front | 847 | **791 (93 %)** | 87 % | 795, 315 |
| the same, turned round | 222 | 125 (56 %) | 32 % | 361, 96 |
| start of the second level | 1,169 | 697 (60 %) | 47 % | 772, 428 |
| the same, turned round | 311 | 126 (41 %) | 24 % | 712, 53 |

- **The engine can hide only by volumes placed in the level** (elf13, [[visible-native]]; what they are: [[visibility-native]], the level's hiders): none held a single object in 440,000 batches there. Pixel counts (occlusion queries) serve lights and glows, not objects.
- **What it costs** (wall against turned round): drawing thread 3.72 against 1.36 ms a frame, elf08 4.67 against 1.23 ms, card 3.06 against 2.48.
- **The long frames of that view**: the main thread's work +1.0 ms against its middle frames (the logic tick, [inferred] from its size and [[main-thread-waits]]), on a frame that the hidden scene has filled already. Turned round the
  same tick stays inside the frame: 1 % low 203 fps, not 162.
- LEVEL OF DETAIL 200 % makes it worse: 1,826 against 2,477 draws in the same view.

## What was proposed (the user said go, 2026-12-25)

Hide by the picture of a few frames ago, as MediEvil does (HZB, results 3 to 4 frames old, matched by object):
1. The renderer makes a small picture of the farthest depth (some 160 x 90) from the finished depth of each frame and sends it to main memory without waiting; it arrives 1 to 3 frames later, with that frame's camera.
2. `visible.cpp` tests each object's box, and each mesh's, against it: hidden if it lies behind in the whole of its rectangle. Anything outside that older view, or near its edge, counts as visible.
3. Only for the picture, not for shadow maps (their own 700 to 800 draws a frame are the next question: many throw shadows that nobody sees).

Risk: something that comes out from behind a corner is there 1 to 3 frames late (4 to 13 ms). To be kept off with a margin from the camera's own movement.
At most (all hidden ones found): 39 % of all draws in the wall view (791 of 2,019), 28 % at the start of the second level (697 of 2,469).

## Timeline

- 2026-12-25: asked by the user, measured, confirmed.
- 2026-12-25, afternoon: the user: "Yes, you can do all that." Shadow maps measured and left; the culling is near the limit of what boxes can do. What holds up the second level: [[task-slots]], [[sound-rays]].
- 2026-12-25, later: built and measured ([[hzb]]); a crash on the way was older ([[particles-before]]).
- 2026-12-29: verified by the user ([[hzb]]). 2027-01-01: the hiders of Blood Meridian natively.
