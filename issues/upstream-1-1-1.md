---
id: upstream-1-1-1
kind: issue
title: "Upstream 1.1.1 against ours: what both have, what only one has, and the move of our work to it"
state: done
priority: high
opened: 2026-12-27
updated: 2027-01-02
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
## Now (2027-01-02): done

`work` was moved to 1.1.1 and 1.1.2 on 2026-12-27, and our current line comes from it. Since 2026-12-29 we do not follow each release of upstream ([[upstream-contributions]]).
Later versions of upstream: what they added is in [upstream-features](../docs/upstream-features-2026-12-31.md), the comparison with 1.3.1 in [data](../docs/data/upstream-1.3.1-2027-01-01.txt).

## Before (2026-12-27)

**`work` is on 1.1.2** since 2026-12-27 (17f4b26, pushed; the user: "Yes, you can do that."), and so is the play build: 2c3fd4b merge of 1.1.1, 4661ed4, 78e39f7, b4f2709, then 1.1.2 without a conflict. All five suites passed.
**Played by the user, 2026-12-27:** "the merged build's .1% lows are better than our pre-merge, and close to 100 FPS higher than theirs in this very very light section. I think we're good to start submitting the PR". (Our own frame times there, stretches of 20 s: 0.1 % low 206 merged, 210 and 217 before the merge, 160 and 134 plain 1.1.1: against plain the same, between ours no difference.) All numbers: [data](../docs/data/work-on-1.1.1-2026-12-27.txt).

- **Conflicts in 13 files.** Where both had built the same, both stay behind their switches: small textures (`KZ_SMALL_TEXTURES=0`: theirs), index lists (`KZ_INDEX_KEEP=0`: theirs), programs by address (`KZ_PROGRAM_TABLE=0`: theirs), native functions (`KZ_NATIVE`).
- **Native functions, worker time a frame** (second level, standing): skinning 3.94 theirs, 2.60 ours; light probes 1.85, 1.55; particle rays 1.40, 1.09; physics rays 0.40, 0.33; all SPU work 22.2, 19.8 (moving 18.7, 17.1). Ours stay on. Theirs stay for elf02's rays and the resampler.
- **Small textures, index lists, skipped copies:** no difference beyond the noise on eight cores (0.91 to 0.96 us a draw). Ours stay on, `KZ_LOADS` too.
- **Against the play build:** the same lows on eight and six cores; the card needs 6 to 8 % less a frame.
- **A fault found by the user while a test ran:** objects flashing in all colours, from both sides' light probes at once. Mended ([[light-probes]]).
- Our native functions get in as upstream's do: no new game code for a new one ([[native-functions]]). The translator's two changes still need one.
- Suites: renderer 762 checks in nine variants, pad, text, unpacking, SPURS 627: none failed.

**Not tried yet:** the cover fix, loading times, HDR and remapping in our version; explosions (the route's replay is only in the test branch); 1.1.1 plain on six cores; Linux.

**The way on, by the user (2026-12-27):** one pull request with all performance fixes once the merge stands, "otherwise we'll keep drifting"; the user would like to coordinate with the author so that no work is done twice: we work on optimization, they on features and direction, "but that's up to them". Contact details go only where the user says.

### Before the move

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
2. The user plays `--next`. If it holds: into `work`, the play build and [PERFORMANCE.md](../docs/PERFORMANCE.md) (its guide still names `REPLACED`).
3. The cover fix, loading and explosions in our version.
4. The pull request: what goes in, in which order, what depends on what; for each function that both have, one version. Its text for the user to edit.

## Timeline

- 2027-01-02: closed, in a review of all notes.
