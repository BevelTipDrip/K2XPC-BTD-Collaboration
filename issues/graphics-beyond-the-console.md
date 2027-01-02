---
id: graphics-beyond-the-console
kind: issue
title: "Later: shadows, level of detail and culling beyond what the console could draw"
state: open
priority: low
opened: 2026-12-27
updated: 2026-12-29
cards:
  - "[[hzb]]"
  - "[[visible-native]]"
issues:
  - "[[upstream-contributions]]"
docs:
  - study-killzone2-engine.md
---
## Now (2026-12-27)

**What the user sees:** shadows pop in at some distance, very noticeable at 4K, "in all of the builds": our work before the merge with 1.1.1, after it, and plain upstream 1.1.1. "I wouldn't be surprised if it's the games native limit." So it is none of our changes, occlusion culling included.
That fits what Guerrilla published ([study](../docs/study-killzone2-engine.md)): every object has a size below which it no longer casts a shadow, and no fade is mentioned. That this limit is what the user sees is not shown.

**What the user wants:** "This port already has a detail slider that increases draw distance, but I want to pursue some graphical enhancements down the road. The agressive culling of the original game isn't' necessary on modern hardware, and it might even add aditional overhead/stutter here
when it could be replaced by more modern culling, atleast in part." Down the road: after the pull request.

Material on this PC only (pictures and recordings of the game stay out of git): F9 of 2026-12-27 01:30 in `<workspace>\captures\bugs`, four 4K screenshots of 01:19 to 01:28.

**2026-12-29: the shadows' limit is found:** elf06 leaves out what looks smaller than a limit ([[shadow-small]], `KZ_SHADOW_SMALL`). Taken over from upstream on `feature/upstream-picks`: SHADOW DISTANCE and STEADY SHADOWS. Pieces of buildings that vanish above 100 % detail (issue 164): not upstream's way (it blows up the pieces' boxes; the user: "there's got to be
better ways of modifying the visibility code"), but a rule of our own in [[visibility-native]], being worked out.

## Next

1. Where the game decides that an object casts a shadow (elf13 runs once more for the shadow maps), and whether LEVEL OF DETAIL and FIELD OF VIEW move that limit. At the place of the F9 recording: step back and forth, LEVEL OF DETAIL 100 and 250, FIELD OF VIEW 80 and 90.
2. The limit by itself: longer, or with a fade. What it costs, in draws and in time.
3. What the engine's own culling costs and saves here, before any of it is replaced: portals and hidden volumes are tested in elf13, natively by now ([[visible-native]]), and [[hzb]] works on what they leave.
