---
id: textures-stay
title: "Textures stay on the card for 20 seconds, up to an eighth of its memory; four times as many texture sets are kept"
digest: "Upstream dropped what 800 batches had not used: 0.2 s at 200 fps. Beyond the budget the oldest go first; the old rule only if that is not enough."
chapter: renderer
plain: "Textures were dropped after 800 batches, which is 0.2 s at 200 fps, and loaded again soon after. Now they stay for 20 seconds."
gain: "not measured alone"
area: renderer
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/151)
files:
  - runtime/src/gpu/texture.cpp
  - runtime/src/gpu/pipeline.cpp
symbols:
  - textures_trim
  - texture_set
settings: []
tests: []
docs:
  - data/small-textures-2026-12-24.txt
issues:
  - "[[drawing-thread]]"
depends_on:
  - "[[small-textures]]"
related: []
checked: 2026-12-24
---
## What it does

`textures_trim` ran once 640 MB or 4,096 textures were reached and dropped all that no draw of the last 800 batches had used. With 500 light probes a frame at new addresses the number was reached every few frames, and 800 batches are
0.2 to 0.3 s at 200 frames a second: what was out of view for a moment was loaded again. Now the budget is an eighth of the card's memory (640 MB to 2 GB) or 8,192 textures, and what goes first is what nobody used for 20 seconds.
`texture_set` keeps 16,384 sets before it takes old ones back, not 4,096.

## Invariants

- `textures_trim`: `seconds` holds the batch number of each of the last 20 seconds; its first entry is the limit.
- An image given back goes to `pool` through `retire_image`, after the batches that use it.

## Interactions

- [[small-textures]] takes the probes out of the count; without it (KZ_SMALL_TEXTURES=0) the number is still reached every few seconds.

## Evidence

[Data](../../docs/data/small-textures-2026-12-24.txt). KB a frame of textures larger than a probe, loaded again: 1 to 24 while the view swings, 0 to 13 all through the user's play of 12.6 minutes, mostly 4 to 10; 0 with the probes
gone from the table, but for one stretch. That was measured with [[small-textures]] alone: what this change adds to it is not measured.

## History and pitfalls

- 2026-12-24: the user: "We should probably hold onto assets in VRAM longer in general [...] Loading assets back into VRAM because they were prematurely deleted is expensive." Pipelines and programs are never dropped; surfaces only when
  another takes their place.
