---
id: upstream-1-1-1
kind: issue
title: "Upstream 1.1.1 against ours: what both have, what only one has, and the move of our work to it"
state: open
priority: high
opened: 2026-12-27
updated: 2026-12-27
cards:
  - "[[rays-native]]"
  - "[[rays-physics]]"
  - "[[skin-native]]"
  - "[[light-probes]]"
  - "[[small-textures]]"
  - "[[index-keep]]"
  - "[[program-table]]"
  - "[[wake-few]]"
  - "[[regflow-tail-calls]]"
  - "[[regflow-interrupts]]"
  - "[[native-functions]]"
issues:
  - "[[upstream-contributions]]"
docs: []
---
## Now (2026-12-27)

The user: "Let's first build their 1.1.1 somewhere else (keep our version(s) intact), then compare their changes to ours."

**Built:** plain 7c32c53 as `K2XPC-upstream/build/package/v111-plain`. Our play build, `work` and all other packages are untouched. To play it: `py -3.14 kb/tools/k2xplay.py --upstream` (a copy of the saves and settings of its own, as it writes settings that ours does not know).
**Played by the user, 2026-12-27, one after the other, "in the same exact area"**, their settings (4K, post effects 1440, MSAA 2), RTSS limit 237: "our .1% lows are twice as high, and our average is roughly 80-100 FPS higher. This build is still blowing 1.1.1 out of the water as far as performance goes."
Overlay and our own frame times agree (sessions up111-20261227-000833 and work-20261227-000942, the hall with the crane, looking the same way, stretches of 10 s):

| | average | 1 % low | 0.1 % low |
|---|---|---|---|
| 1.1.1, overlay | 145 (with loading) | 113 | 105 |
| 1.1.1, frame times | 135 to 138 | 112 to 116 | 106 to 107 |
| ours (439a0cb), overlay, two pictures | 170 and 215 (with loading) | 231, 227 | 204, 217 |
| ours, frame times | 237, the limit | 223 to 233 | 206 to 224 |

Ours stands at the limit there, so the distance is at least that. Eight cores; six not compared.

**Cover:** in that session ours logged "post effects: not on images: step 5 (enlarge)" from 115 s on: the fault of upstream's issue 110 (cover with POST EFFECTS RESOLUTION above ORIGINAL costs the card twice as much), mended in 1.1.1. It touches the user's own settings.

What follows is from the code and from upstream's `docs/NATIVE.md`. The two sets of times were measured on different PCs and in different ways, so they do not say who is faster.

| | Upstream 1.1.1 | Ours |
|---|---|---|
| Rays, a shape's byte code | natively in wws04, elf04 and elf02; goes on through Havok's small store of pieces, so that all it leaves is the same; "about half" | natively in wws04 and elf04, read straight from the game's memory: with the walk 20.6 to 8.3 us and 24.6 to 10.8 |
| Rays, the walk | 8 to 5 and 22 to 17 us, the same way | in the numbers above |
| Skinning | 7.3 to 3.4 us a call | 5.7 to 1.8 ms a frame |
| Light probes, both halves | 5.4 to 1.4 and 1.9 to 1.5 us; the grid of 211 KB is no longer copied, some 2 KB of it are read | 4.2 to 1.0 us a call |
| Small textures | one image for equal contents | the same idea |
| Fragment programs by address | a small table in front of the two maps; the maps still grow | a table of fixed size: the maps' doubling was a frame of 17.5 ms ([[program-table]]) |
| Index lists | turned round again in each frame, 16 at a time, straight into the upload memory; keeping them was slower there | kept in video memory until a page of theirs is written to |
| Waking workers | as many as there is work for: less processor time | tried ([[wake-few]]) and dropped, as the frames got no evener |
| How a native function gets in | the finished game module's function is overwritten with a jump when it is loaded: **no new build of the game code** | the translator leaves a question in it: a new build |

**Only theirs:** a job's program and what it never reads are not copied into the local store (`KZ_LOADS`; "half of all that is copied"); whole packets of registers at once; files unpacked on the calling thread; loading stops half as long; cover with POST EFFECTS RESOLUTION above ORIGINAL; the synthesiser's resampler; HDR,
remapping and the rest of the menu.

**Only ours:** the physics' collisions ([[collide-native]], [[mesh-triangle]]), what is in view ([[visible-native]]) and the particles' vertices ([[particle-vertex]]) natively, the last two of which upstream looked at and held for not worth it; both changes of the translator; [[hzb]], [[particles-half]], [[list-halves]],
[[queue-stages]], [[frames-ahead]], [[tick-spread]], [[ray-memory]], [[sound-rays]] and what else is in [PERFORMANCE.md](../docs/PERFORMANCE.md).

## Next

1. Plain 1.1.1 against ours: done by the user on eight cores (above). Six cores still to do.
2. Move `work` to 1.1.1 on a branch of its own: 13 files conflict (see [[upstream-contributions]]).
3. There: their native functions against ours, one by one (`KZ_NATIVE`, `KZ_RAYS_NATIVE` ..); keep the better one each.
4. **Hook our native functions the way upstream does** (`replace.h`): then they need no new build of the game code, which is what upstream wants. The translator's two changes do need one.
