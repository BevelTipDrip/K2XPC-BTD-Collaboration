---
id: small-textures
title: "Small textures share images of 256 layers and are found by their contents (KZ_SMALL_TEXTURES=0: off)"
digest: "A layer changes hands: gen goes up, small_known loses the key, never while a draw of the last 100 batches uses it. Pieces stay in VK_IMAGE_LAYOUT_GENERAL."
chapter: renderer
plain: "Hundreds of tiny textures (light probes) were made anew in every frame. They now share large images and are recognised by their contents."
gain: "average 148 → 161 fps, 1 % low 122 → 134 in a heavy view"
area: renderer
status: active
default: on
origin: ours
upstream: candidate
files:
  - runtime/src/gpu/texture.cpp
  - runtime/src/gpu/vk.cpp
  - runtime/src/gpu/vk.h
  - runtime/src/gpu/state.cpp
symbols:
  - small_get
  - small_take
  - small_known
  - SmallTexture
  - SmallUpload
settings:
  - KZ_SMALL_TEXTURES
tests:
  - tests/rsx textures
docs:
  - data/small-textures-2026-12-24.txt
issues:
  - "[[drawing-thread]]"
depends_on: []
related:
  - "[[textures-stay]]"
  - "[[vertex-keep]]"
checked: 2026-12-24
---
## What it does

wws05 writes the light probe of each object to new memory in every frame: 8x8 texels, 256 bytes, 500 to 640 a frame at the start of the second level. Each was a texture of its own: image, two barriers, copy command, view, set of
textures. Now a texture of one level, up to 256 texels and 1 KB, is looked up by its contents (`small_get`: hash of the bytes, shape, format, channel order) among those the card has. A new one gets the next free layer of an image of
256 layers (`small_take`); the recorder makes one copy command of neighbours (`SmallUpload`, `record`).

## Invariants

- `small_get` copies the bytes first and hashes and uploads the copy: what is looked up is what is on the card, whatever the game writes meanwhile.
- A layer is given to another content only after 100 batches without a draw (there are 32 on the way at most). `small_take` then removes the old key from `small_known` and raises `gen`, so that units which remember it look again.
- `SMALL_KEPT` (4096) stay before the first is given up.
- The shared images stay in VK_IMAGE_LAYOUT_GENERAL: a layout change of one layer would have to know who reads the others. `bind_texture` gives that layout for a `piece`.
- `texture_get` comes after `surface_textures`: what the card itself drew never gets here.

## Interactions

- [[textures-stay]]: with the probes out of `cache`, the larger textures are no longer pushed out by them.
- Upstream's `KZ_SMALL_WATCH` (1.1.0: textures up to 1 KB are compared, not watched) concerns the same textures; they no longer reach that code unless this is off.
- `textures_check` (upstream's test of what the card made of each upload) does not see these.

## Evidence

[Data](../../docs/data/small-textures-2026-12-24.txt). Heavy place of the second level, detail 200 %, nine steps of the series, before the limiter:

| | off | on |
|---|---|---|
| standing still: average, 1 % / 0.1 % low | 148, 122 / 111 fps | 161, 134 / 121 |
| swinging view, first pair | 189, 115 / 101 | 195, 125 / 117 |
| swinging view, second pair | 190, 112 / 101 | 193, 119 / 110 |

- New probes a frame: 7 to 10 of 570 to 626 standing still, 15 to 25 % of them while the view swings.
- Time in `draw()`: textures 1,150 to 760 us a frame, state and pass (with the sets of textures) 1,030 to 660.
- Renderer suite: 541 checks in each of four variants, 0 failed, 0 validation errors; four mistakes put in on purpose, each caught after the test was made stronger.
- Pictures with and without look the same.

## History and pitfalls

- 2026-12-24: agreed with the user as "the light probes together". That they mostly are the same as in the frame before was found on the way.
- `small` is a macro of the Windows headers: the members are called `pieces`.
