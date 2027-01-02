---
id: shadow-small
title: "KZ_SHADOW_SMALL: how small a thing may look and still throw a shadow"
digest: "The shadows that pop in and out: elf06 leaves out what looks smaller on the screen than least x its own measure. Native lists only (KZ_SHADOWS_NATIVE)."
chapter: renderer
plain: "The console leaves out the shadow of everything that looks small, from one frame to the next. At 4K one sees it. The limit can be set lower now."
gain: "a tenth of the limit: 44 and 32 % more things with a shadow in two views; 1 % low 217 → 211 and 199 → 185 fps (one run each)"
area: spurs
status: active
default: off
origin: ours
upstream: no
files:
  - runtime/src/shadows.cpp
symbols: []
settings:
  - KZ_SHADOW_SMALL
tests: []
docs: []
issues:
  - "[[graphics-beyond-the-console]]"
depends_on:
  - "[[shadows-native]]"
related:
  - "[[shadow-parts]]"
checked: 2026-12-29
---
## What it does

Per cent of the level's own limit: 100 as on the console, 10 ten times smaller things, 0 everything. It holds for the size as the camera sees it (sun and lamps) and as the light sees it. The log counts the things in a list and in a map.

## Invariants

- The lists of a map have room for 7,168 things a step ([[shadows-native]]): some 500 are used at 10 %.

## Interactions

- Upstream's SHADOW DISTANCE (1.1.4, 1.1.6; taken over on feature/upstream-picks) moves how far the sun's maps reach, this which things are in them. STEADY SHADOWS: the same blur in every step.

## Evidence

- PC, second level, SHADOW DISTANCE 300, STEADY SHADOWS on (ss-100, ss-10; one run each): things in a map 320 to 461 and 288 to 381. Pictures alike at that dark place. Worked out from the same two recordings on 2027-01-02, drawn frames, 1 % / 0.1 % low: 217 / 177 to 211 / 130 and 199 / 176 to 185 / 166 fps.
- To be judged by the user where they saw it.

## History and pitfalls

- 2026-12-29: the user: "I wanted to change the draw distance settings to get rid of the games aggressive pop-in and shadows cutoffs."
