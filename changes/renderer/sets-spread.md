---
id: sets-spread
title: "Texture sets are taken back a few at a time, oldest first (KZ_SETS_SPREAD=0: all at once)"
digest: "All 16,384 sets were looked through for idle ones: 1.1 ms a second in motion. Never give out a set the card still uses: used + 200 batches, and finished."
chapter: renderer
plain: "When texture sets ran out, all 16,384 were searched at once. Now a few at a time, oldest first."
gain: "no more stalls of 1.1 ms while the camera moves"
area: renderer
status: active
default: on
origin: ours
upstream: submitted https://github.com/dodoflump/K2XPC/pull/133
files:
  - runtime/src/gpu/pipeline.cpp
  - tests/rsx/run.sh
symbols:
  - texture_set
settings:
  - KZ_SETS_SPREAD
tests:
  - tests/rsx scenes (KZ_SETS_SPREAD=64)
docs:
  - data/gpu-starved-2026-12-25.txt
issues:
  - "[[gpu-starved]]"
depends_on: []
related:
  - "[[program-table]]"
  - "[[textures-stay]]"
checked: 2026-12-25
---
## What it does

`texture_set` keeps a descriptor set for each combination of textures. When none was left to give out it looked through all of them for those no draw had used for 200 batches: 1.0 to 1.2 ms of the drawing thread, about once a second
while the view turns. Now each new set looks at up to 32 of the oldest (`made`, in the order they were made; one still in use goes to the end). If all of those are in use, a new pool is made, of 512 sets, not 4,096 (0.24 ms, not 0.8).

## Invariants

- A set is given out again only if its last batch is 200 back **and** finished. All 16 bindings are written, as before: none may keep a view that was destroyed.
- Each key in `sets` is in `made` exactly once.

## Interactions

- [[textures-stay]] raised the limit from 4,096 to 16,384 sets, which made the search rarer but longer. Upstream's is at 4,096.

## Evidence

See [[program-table]] (measured together). In the 45 s: 40 searches of 1.0 to 1.2 ms without it, none with it.

## History and pitfalls

- 2026-12-25: with 16,384 sets a set given out too early does no harm in the suite, as the oldest is long done with: the test needs the limit of 64. Vulkan's validation then reports it, the pictures do not show it.
