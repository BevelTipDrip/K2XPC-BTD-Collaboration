---
id: upscaling
kind: issue
title: "DLSS and FSR upscaling in K2XPC's renderer"
state: open
opened: 2026-12-22
updated: 2026-12-22
cards: []
docs: []
aliases:
  - DLSS
  - FSR
---
## Now (2026-12-22)

From the fork's GitHub description (the user's words): "features (DLSS, FSR, Frame generation, ...)". Not started.

What an upscaler needs and what K2XPC has is not studied yet. Known from upstream's docs: the renderer draws at an
internal height (`KZ_HEIGHT`, the settings' resolution) with MSAA modes, and runs the post effects on the GPU at their
own resolution (`docs\POST.md`, `docs\RENDERER.md`). An upscaler needs at least depth and motion vectors for the
picture before the post effects and HUD [inferred: what the game provides for motion vectors is unknown].

From MediEvil (study [study-medievil-tools](../docs/study-medievil-tools.md)): it has DLSS and FSR work (`plan-dlss.md`,
`plan-fsr.md` in its kb, its `ngx_probe` for the Vulkan extensions DLSS needs). Read those before planning; copy, never
run in place.

Next step: a study, `docs/study-upscaling.md`: where in K2XPC's frame an upscaler would sit, what inputs exist, what
MediEvil learned; then a plan for the user to choose from.

## Ruled out

None yet.

## Evidence

None yet.

## Timeline

- 2026-12-22: opened from the fork's description.
