---
id: draws-seen
title: "KZ_DRAW_SEEN=n: how many draws of the solid scene can be seen at all"
digest: "Each draw of the solid scene again against the finished depth, pixels counted: 0 = hidden. In a view of a wall 93 % are. A measurement: that frame costs double."
chapter: measure
plain: "Draws the scene a second time and counts how much of each object can be seen."
gain: "facing a wall, 93 % of the draws were hidden: the reason for hzb"
area: tooling
status: diagnostic
default: off
origin: ours
upstream: no
files:
  - runtime/src/gpu/state.cpp
  - tests/rsx/test.cpp
  - tests/rsx/run.sh
symbols:
  - seen_flush
  - seen_draw
  - seen_collect
settings:
  - KZ_DRAW_SEEN
tests:
  - tests/rsx scenes (draws seen; KZ_DRAW_SEEN=1)
docs:
  - data/hidden-draws-2026-12-25.txt
issues:
  - "[[hidden-objects]]"
depends_on: []
related:
  - "[[wait-audit]]"
checked: 2026-12-25
---
## What it does

In every n-th frame the draws into three or more colour targets with depth writes (the G-buffer) are kept, and made once more when the first draw into something else comes: depth test "or equal", no depth writes, no stencil, each in a
query of its own. A draw with no pixel was hidden, or killed, or outside the picture: it could have been left out. The log has a line for each such frame: kinds of draws (shadow maps, depth alone, solid, over it, whole pictures), how
many are hidden, how many show under 64 pixels, and the corners (indices) of each.

## Invariants

- Blended draws into the G-buffer (decals) are not looked at: made twice they would change the picture. The others write the colours that are there already.
- The queries have tallies of their own; the engine's counting is ended before and not touched.
- The repeated draws read the frame's own uniforms and vertices in the rings: right only within the same frame.

## Interactions

- What is drawn after the first other pass is judged by itself: the number of hidden ones is, if anything, too low.

## Evidence

Scene "draws seen": four sheets, two hidden, found as such, the picture unchanged. In the game: [data](../../docs/data/hidden-draws-2026-12-25.txt), [[hidden-objects]].

## History and pitfalls

- 2026-12-25: made to answer the user's question whether occlusion culling works at all.
