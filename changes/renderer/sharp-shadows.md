---
id: sharp-shadows
title: "SHADOW EDGES: SOFT, and how far it goes (SHADOW SOFTENING DISTANCE)"
digest: "The sun is drawn once per map, the farthest first. SOFT only near by: the other maps must get STEADY SHADOWS, or one sees the border between them."
chapter: renderer
plain: "The game looks at a few places of its shadow map a fixed way apart, so edges stand there several times or in steps. SOFT looks at many: sharp at the feet, softer farther away; only close by, to the middle, or everywhere."
gain: "looks, not speed"
area: renderer
status: active
default: off
origin: ours
upstream: no
files:
  - runtime/src/gpu/pipeline.cpp
  - runtime/src/gpu/shader_fp.cpp
  - runtime/src/gpu/state.cpp
  - runtime/src/port_settings.cpp
symbols:
  - sun_blur
  - sun_step
  - soft_shadow
  - sun_program
settings: []
tests:
  - tests/rsx
docs:
  - data/shadow-softness-2026-12-31.txt
  - data/new-options-2026-12-31.txt
issues:
  - "[[graphics-beyond-the-console]]"
depends_on: []
related:
  - "[[upstream-features]]"
checked: 2026-12-31
---
## What it does

The user, 2026-12-31: "let's do our own investigation into why the shadows look so soft/grainy", then, on SHARP: "there is stair stepping on the edge of the shadows [...] I'd say actually soft shadow edges would be one of the bigger visual wins."

`shadow_edges` (0, 1) and `shadow_soft_distance` (1, 2, 3) in port_settings.txt, SHADOW EDGES and SHADOW SOFTENING DISTANCE in the menu below STEADY SHADOWS; both take effect at once.

- **ORIGINAL**: as the console. The places at which a program looks into its map (four to twelve, each look 2x2 texels wide) are a fixed part of the map apart, made for 1024: at 4096 the edge stands there several times beside itself.
- **SOFT**: upstream's 4096 SOFT (1.2.1; `soft_shadow`), here at any SHADOW QUALITY: 8 looks for what stands before the light within 5 cm, then 12 compared ones in a circle as wide as the sun or the lamp makes it at that distance, turned from pixel to pixel. No steps, a very fine dither.
- **SHADOW SOFTENING DISTANCE** (the user, 2026-12-31: "make it "close, mid, far". Close softens only the first tier, mod tier 1 and 2, and far does all 3."): the sun is drawn once for each of its maps (most levels: to 8, 20 and 60 m, times SHADOW DISTANCE). CLOSE (the default) is soft in the nearest, MID in the two nearest, FAR in all, also in a fourth. Which map a draw has is told by its width against those of the picture before (`sun_step`). The others get STEADY SHADOWS whatever that is set to. Lamps have one map and are always soft.

## Invariants

- Which programs, and where their constants stand: `sun_programs` (12 of the sun, 22 of lamps), upstream's table.
- Never read the constants where the card's memory may be: they are worked out on the side (`fprog_constants`).
- SOFT is part of a pipeline's key (KEY_SOFT), and the list on the disk never has it.

## Interactions

- Both forms of a program are prepared ahead when only some maps are soft (`pipelines_for`), 71 more at the user's settings; else the first look at the sun would wait for them.
- STEADY SHADOWS and SHADOW DISTANCE scale the same places; in a soft map they do no harm.
- Our 1.1.6 base had no lamps in the table: they are only for SOFT.

## Evidence

- SOFT equals upstream's own 1.2.1 to the pixel (bug_20261227_013003 at 4096, MSAA 4x, 3840x2160), 0 validation errors.
- Cost of SOFT in the game (4K, MSAA 4x, one run each): 0.13 to 0.19 ms of the card a picture, 322 to 342 W at VRR; standing 0.1 % low 236.8 against 236.7, turning 158.5 and 171.5 against 176.7, more apart between themselves than from ORIGINAL (data/new-options-2026-12-31.txt). Upstream gives 0.3 to 1 ms on an RTX 3080; not compared.
- SOFT at other sizes (replay of bug_20261227_013003, looked at): shadow maps of 1024, 2048 and 4096, picture 2160 and 800 high: edges smooth in all; at 1024 a thin shadow breaks up in the second map. ORIGINAL falls apart where the second map begins, at every size; SOFT hides that border. The replay's GPU times spread more (0.3 ms) than SOFT costs: no figure for 800p.
- CLOSE, MID and FAR (replay of three recordings, 4K, 4096): FAR equals the SOFT before and ORIGINAL the one before to the pixel, 0 validation errors. With CLOSE alone the border between two maps showed; with STEADY SHADOWS in the others it is gone (captures/pages/shadows-close-far-2026-12-31.png, this PC only).
- In the game at the user's settings (4096, SHADOW DISTANCE 300, STEADY SHADOWS on, uncapped, one run each): card 2.971 ms ORIGINAL, 3.080 CLOSE, 3.165 FAR; standing 299.5 / 293.9 / 288.8 fps, 0.1 % low 216.1 / 218.7 / 210.8; turning 304.7 / 292.2 / 288.2, 172.0 / 170.3 / 164.3 (data/new-options-2026-12-31.txt).
- Suites (pad, text, mouse, settings, renderer in nine variants): 0 wrong. In the PC start version since 2026-12-31 (release/btd-0.1, 90b5067, not pushed) and in the Deck's app.
- Steam Deck (60 Hz, AUTO, MSAA 2x, shadow maps as the picture): CLOSE 0.3 to 0.5 ms of the card a frame, FAR 0.5 to 0.7, of some 10; 60 held, turning 15 to 21 of 882 pictures more than 0.5 ms off against 5 to 8 (data/new-options-2026-12-31.txt).
- **Not tried:** lamps by eye in the game, a level with four maps, the zoom while CLOSE is on.
- Pictures side by side: captures/pages/shadows-three-ways-2026-12-31.png (this PC only).

## History and pitfalls

- 2026-12-31: SHARP came first and is right about the double edges; at the pixel its steps show. SOFT was taken over the same night (feature/soft-shadows, c86225e, this PC only).
- 2026-12-31: SHARP (the places as many texels apart as on the console) is gone again; the user: "the "sharp" shadow setting doesn't look good at all in my opinion". It was in no start version and no release.
- 2026-12-31: the user found "150%+soft+close+stable" very good on the desktop, but by the log SHADOW EDGES stood at ORIGINAL in both sessions: only the distance was changed (MID, then CLOSE), which does nothing without SOFT. The menu does not say so. Proposed: a change of the distance switches SOFT on; the user: "Let's just wait on that, because I'm not sure that's how I want the menu to work."
- Two recordings misled at first: constants alike in a water program, and a program changed that the last picture did not use. Look where the pictures differ before believing them.
