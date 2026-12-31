---
id: sharp-shadows
title: "SHADOW EDGES: ORIGINAL, SHARP or SOFT, for the sun and the lamps"
digest: "The places a program looks at are constants, each from the one before: scale them all or none. SOFT finds the middle again from the first of them."
chapter: renderer
plain: "A finer shadow map alone hardly showed: the game looks at a few places a fixed way apart, so edges stood there several times. SHARP moves the places together; SOFT looks at many and is sharp at the feet, softer farther away."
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

`shadow_edges` in port_settings.txt, SHADOW EDGES in the menu below STEADY SHADOWS; takes effect at once.

- **ORIGINAL**: as the console. The places at which a program looks into its map (four to twelve, each look 2x2 texels wide) are a fixed part of the map apart, made for 1024: at 4096 the edge stands there several times beside itself.
- **SHARP**: the places as many texels apart as on the console, whatever the map has (`sun_blur`). As many looks as before. One clean edge, but with steps where a texel is larger than a pixel.
- **SOFT**: upstream's 4096 SOFT (1.2.1; `soft_shadow`), here at any SHADOW QUALITY: 8 looks for what stands before the light within 5 cm, then 12 compared ones in a circle as wide as the sun or the lamp makes it at that distance, turned from pixel to pixel. No steps, a very fine dither.

## Invariants

- Which programs, and where their constants stand: `sun_programs` (12 of the sun, 22 of lamps), upstream's table.
- Never read the constants where the card's memory may be: they are worked out on the side (`fprog_constants`).
- SOFT is part of a pipeline's key (KEY_SOFT), and the list on the disk never has it.

## Interactions

- STEADY SHADOWS and SHADOW DISTANCE scale the same places; with SHARP they do not count, with SOFT they do no harm.
- Our 1.1.6 base had no lamps in the table: they are only for SHARP and SOFT.

## Evidence

- SOFT equals upstream's own 1.2.1 to the pixel (bug_20261227_013003 at 4096, MSAA 4x, 3840x2160), 0 validation errors.
- Cost of SOFT in the game (4K, MSAA 4x, one run each): 0.13 to 0.19 ms of the card a picture, 322 to 342 W at VRR; standing 0.1 % low 236.8 against 236.7, turning 158.5 and 171.5 against 176.7, more apart between themselves than from ORIGINAL (data/new-options-2026-12-31.txt). Upstream gives 0.3 to 1 ms on an RTX 3080; not compared.
- SOFT at other sizes (replay of bug_20261227_013003, looked at): shadow maps of 1024, 2048 and 4096, picture 2160 and 800 high: edges smooth in all; at 1024 a thin shadow breaks up in the second map. ORIGINAL falls apart where the second map begins, at every size; SOFT hides that border. The replay's GPU times spread more (0.3 ms) than SOFT costs: no figure for 800p.
- Asked by the user, not built: SOFT only close by. The sun is drawn once per map (most levels: to 8, 20 and 60 m, times SHADOW DISTANCE), so KEY_SOFT could be set for the nearest only; the farther ones would then want SHARP, or the border is back.
- **Not tried:** the Steam Deck, SHARP's cost, lamps by eye in the game.
- Pictures side by side: captures/pages/shadows-three-ways-2026-12-31.png (this PC only).

## History and pitfalls

- 2026-12-31: SHARP came first and is right about the double edges; at the pixel its steps show. SOFT was taken over the same night (feature/soft-shadows, c86225e, this PC only).
- Two recordings misled at first: constants alike in a water program, and a program changed that the last picture did not use. Look where the pictures differ before believing them.
