---
id: frame-generation
kind: issue
title: "Frame generation for K2XPC"
state: open
opened: 2026-12-22
updated: 2026-12-22
cards: []
docs: []
---
## Now (2026-12-22)

From the fork's GitHub description (the user's words): "features (DLSS, FSR, Frame generation, ...)". Not started.

Depends on much of what [upscaling](upscaling.md) needs (motion vectors, depth, a place before the HUD) and on
presentation and pacing (the `present` area): upstream's frame limiter, display sync and "INPUT DELAY REDUCED" (`docs\INPUT.md`,
`docs\PC_SETTINGS.md`). MediEvil has `plan-fsr-frame-generation.md` in its kb: read before planning.

Next step: after the upscaling study, a study of K2XPC's present path for frame generation.

## Ruled out

None yet.

## Evidence

None yet.

## Timeline

- 2026-12-22: opened from the fork's description.
