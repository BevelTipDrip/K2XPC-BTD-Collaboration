---
id: upstream-contributions
kind: issue
title: "How changes go to upstream K2XPC: licence, rules, form, whose words"
state: open
opened: 2026-12-22
updated: 2027-01-02
cards:
  - "[[game-stamp-pycache]]"
  - "[[ray-split]]"
  - "[[frames-ahead]]"
  - "[[list-halves]]"
  - "[[lights-early]]"
  - "[[ray-memory]]"
  - "[[particle-feeders]]"
  - "[[skin-native]]"
  - "[[main-waits]]"
  - "[[small-textures]]"
  - "[[textures-stay]]"
  - "[[f9-recorder]]"
docs:
  - data/upstream-first-2026-12-24.txt
  - data/series-2026-12-24.txt
  - data/series-1.1.0-2026-12-24.txt
  - data/heavy-level2-2026-12-24.txt
  - data/ladder-2026-12-24.txt
  - data/series-second-half-2026-12-24.txt
---
## Now (2027-01-02): no pull request of ours is open, none is planned for a while

The user, 2027-01-02: "We should probably withdraw all of our open PRS, because the code has changed significantly. We'd also need to update our code to use their newest release if we wanted to submit another pr, and I don't plan on doing that for awhile".
#150 to #155 were closed the same day with the user's go, each with one comment in their name (the code has changed a lot since; a new one would be made on the then current version); the one on #152 names its two faults.
They had no comment or review, and were made on 1.1.2; upstream was at 1.3.3. The branches stay on the fork, so they can be opened again. Until the user asks for it, nothing new is made for upstream.

| Pull request | State (read on GitHub 2027-01-02) |
|---|---|
| [#133](https://github.com/dodoflump/K2XPC/pull/133) | closed by the author, as it was split into smaller ones |
| #146 to #149: [[f9-recorder]], [[main-waits]], [[program-table]] with [[sets-spread]], [[newest-count]] with [[script-refs]] | merged on 2026-12-28 (local time), in upstream since 1.1.3 |
| [#150](https://github.com/dodoflump/K2XPC/pull/150) to [#155](https://github.com/dodoflump/K2XPC/pull/155) | open, for upstream to take if it wants them |

- **Decided (the user, 2026-12-29):** "They can pull the PRs if they want, but I won't waste further effort on constantly revising them to work with the current version". So no rebases and no answers of ours unless the user asks. Every push to those
  branches, every comment and every new pull request needs its own go.
- **Our own line is the base of further work**, with single corrections taken over from upstream ("Yes, carry on like that"). Releases of our own: [[first-release]].
- **Two faults that we know of are in #152:** [[pull-request-152-faults]].
- What the author asked for, pull request by pull request: the table of 2026-12-28 below. The rule he wrote: "Anything that changes how the game looks needs to be a menu option that's off by default."
- Upstream has no licence file: [licence-statement](../docs/licence-statement.md). What upstream added since our base: [upstream-features](../docs/upstream-features-2026-12-31.md).

## Before (2026-12-28): the author's answer to pull request 133, checked in the code

"Thanks, this is really good work [...] I can't merge it as one piece. It changes a lot at once, forces a rebuild of the game code, and hasn't been tried on AMD, Intel, Linux or the Steam Deck. I'd like to take it in smaller parts instead." The user: "I want to check the validity of their comments there."
All five points hold (branch `pr/performance-1.1.2`; the same code is in `work`):

| Point | In the code | To do |
|---|---|---|
| Two queue threads can freeze for good | **Yes.** `rd()` in `fifo_main` reads commands with `waiting` false; on a page the card owns it sleeps in `on_fault` until `watch_service`; `stage_main` with an empty pipe calls that only while `waiting` is set. Never seen (868 logs with two threads, not one such read) | the empty renderer also looks at `watch_waiting` |
| ... on for every processor | **Yes**, only the placing on one core asks for two processors to a core | by the number of processors |
| Particles: 15 times a second at 30 fps | **Yes**, `half_rate` never asks for the frame rate | only while frames are short enough; an option, off |
| Hidden objects: doors, vehicles, walls; depth up to 5 frames old, 167 ms at 30 fps | **Yes**: `OLDEST` = 5, the margins know the camera only. Nobody has seen it; at 237 fps it is at most 21 ms | an age in ms, not in frames; an option, off |
| `kGameLinkVersion` still 2 | **Yes, by the rule in game_link.h.** The launcher rebuilds all the same, as its stamp counts `tools/` (hooks.txt, spurecomp); only a start past the launcher would take an old module. Upstream changed hooks.txt in 1.0.3 and 1.0.5 without a new number | 3, in the first part that needs a rebuild |
| Unmapping: `alone` cleared after the unmap | **Yes**: `section_unmap` unmaps, then `rsx_discard`, then `view_gone`. A renderer that arms the page in between ends in `kz_fatal` ("cannot change the protection"). Upstream has the same order for ordinary memory (runtime.cpp: VirtualFree, then rsx_discard) | `view_gone` and the discard first, then the unmap |

**Asked for:** separate pull requests for the F9 recorder (484d425) and the input memory (e71750a), "small, need no rebuild": both apply to 1.1.2 by themselves (9 and 12 lines). Then the tables (425e11b), "rebased so it stands alone": conflicts in pipeline.cpp and both test files.
**Found by us on the way to the Steam Deck (2026-12-28):** pull request 133 does not link with upstream's own Linux scripts: `sub_004E0750` is hooked and still in `k2xpc_game.def` ([steam-deck](../docs/steam-deck.md)). Any part with that hook needs it.
**Decided by the user, 2026-12-28:** still separate pull requests; what is directly related goes together ("if we update the hidden object behavior, or the every-other frame fix it should be one PR, not seperate ones"); the grouping is ours to decide.

**The rule:** "Anything that changes how the game looks needs to be a menu option that's off by default."

**Prepared on 2026-12-28, on this PC only** (each from `upstream/main` 2d95fd5; all four merge with each other without a conflict; no rebuild of the game code):

| Branch | Commit | What | Checked |
|---|---|---|---|
| `pr/f9-recorder` | 66b7d5e | [[f9-recorder]] (484d425) | renderer suite 4 variants, links for Linux |
| `pr/input-memory` | fb52ca5 | [[main-waits]] (e71750a) | pad, text, links for Linux |
| `pr/draw-tables` | c2ae4f7 | [[program-table]] and [[sets-spread]] (425e11b) without what #133 has before it: sets are looked through from 4,096 on, as upstream has it, not from 16,384 | renderer suite 536 checks in 6 variants, links for Linux |
| `pr/two-waits` | 8010427 | [[newest-count]], [[script-refs]] | on the fork since 2026-12-27; links for Linux |

| `pr/even-frames` | 0ddc4e4, 6b65971 | [[post-at-once]] and [[present-thread]], cut out anew: no KZ_EVEN_PACE, no measuring code. On by itself where the card has two queues that can draw, else all is as before. **No rebuild:** the game's clock (66D468) is replaced at load (`replace_function`), not by a hook | renderer suite 535 checks in 4 variants |

**2026-12-28, 16:00: nearly nothing needs a rebuild.** All of #133 but two changes of the translator (`spu_clear`, the registers in Havok's programs) runs with the author's own game module: the hooks are set when it has been loaded (`test/no-rebuild` a6fd7c8, `at_load.h`; [data](../docs/data/small-prs-2026-12-28.txt)). So the set becomes: the five small ones; the rest of #133 as one series without a rebuild, with the two queue threads in it (alone they do harm); hidden objects and particles at half rate with a menu switch each; the translator last, the only one with a rebuild.

**2026-12-28: the set is open upstream** (the user: "Yes, you can push and open the PRs."), base `main`, all mergeable: 1 to 10 are [#146](https://github.com/dodoflump/K2XPC/pull/146) to [#155](https://github.com/dodoflump/K2XPC/pull/155), in this order. All branches and `work` are on the fork. The answer to the author is [posted in #133](https://github.com/dodoflump/K2XPC/pull/133#issuecomment-8166383543); it offers to close #133.
 Texts and the answer to the author: `K2XPC-upstream/build/pr/`. Results: [data](../docs/data/pull-requests-2026-12-28.txt).

| | Branch | On top of | What |
|---|---|---|---|
| 1 to 5 | as above | 1.1.2 | the small ones |
| 6 | `pr/stays-on-card` 35fda0f | 2 and 3 | [[textures-stay]], [[vertex-keep]], [[index-keep]], [[vertex-vram]]; alone: no gain |
| 7 | `pr/less-waiting` ff4cdb5 | 1 to 6 | 18 commits of its own, each builds: the rest of #133 without new game code, the queue threads (from 16 processors on), and [[quality-keep]], [[views-shared]], [[shadow-parts]] |
| 8 | `pr/hidden-objects` 4be6928 | 7 | [[hzb]] with today's margins and OCCLUSION CULLING in the menu, on |
| 9 | `pr/half-rate-particles` 4df6013 | 7 | [[particles-half]] as HALF-RATE PARTICLES in the menu, off |
| 10 | `pr/translator` 232ecb6 | 1.1.2 | [[regflow-tail-calls]], [[spu-clear]], [[game-stamp-pycache]]: the only one that asks for new game code. `kGameLinkVersion` stays, as no hook or export is added |

All suites pass (renderer 9 variants, SPURS 627, pad, text), all link for Linux. The stamp's correction had been in 7 and would have asked every player for a rebuild: its formula changes. Anything that touches `sdk/` or `tools/` belongs into 10.
Test version of all: `test/all-prs` 4cbabea. The thread that presents hides from anything that reads the flips: measure the present calls (`KZ_PRESENT_LOG`).

**To look at for every part:** a PPU function can be replaced at load and its original still called (upstream's replace.h), so many of our hooks may need no rebuild either. Not possible where a function was inlined, or where the translator itself changed.

Each by itself on plain 1.1.2 shows no gain ([data](../docs/data/small-prs-2026-12-28.txt)); the texts say so. F9 recordings replay as before.
Texts and a draft answer to the author: `K2XPC-upstream/build/pr/` (in no repo). `tools/linux/linkcheck.sh` builds and links any branch with upstream's own Linux scripts, half a minute each.
**2026-12-28, night: 1.1.3 has #146 to #149, and the author closed #133** ("since you split it into smaller pull requests"); #150 to #155 stay open. His review asks for:

| PR | He asks for | Ours |
|---|---|---|
| 150 | the list of images emptied at a change of the window; a clock that is never ahead; a menu option, off at first | done on `rework/even-frames` 8cb44ac (on 1.1.3, this PC only): EVEN FRAME TIMES on the DISPLAY page, switched while the game runs. rsx 536 checks, pad, text: no failure; links for Linux. Not tried in the game yet. Its text is rewritten |
| 151 | the old way when video memory runs out, instead of the end; he tries a 4 GB card and a Deck first | open. It scales by the size of the card, not by what is free; the end at a failed allocation is upstream's own (`VKC`), our change only needs more (textures up to 2 GB, vertices 256 MB) |
| 152 to 154 | on the experimental branch first | conflicts with 1.1.3 to be resolved |
| 155 | waits | |

**All together (the user, 2026-12-28; done the same day, see "the set is open upstream" above):** "I'd like to submit all the PRs at the same time, Including the neweat performance patches and frame stabilization work." So nothing was opened until the whole set was ready: the two bugs put right, the even pacing, hidden objects and particles with their corrections, the rest of #133.
**On the rebuild (the user, 2026-12-28):** "I think the rebuild of the game code is a necessary evil, because ultimately, the trade off is much higher frame rates." So: separate pull requests, all that need one in a single release.
(Overturned 2026-12-29, see Now: the rest is no longer moved.) Still to come: the author's review; each time one is taken, the rest moved onto it.

## Before that (2026-12-27)

**Open since 2026-12-27: https://github.com/dodoflump/K2XPC/pull/133**, 23 commits on 1.1.2, with the user's own note in front (the user: "Yes, you can open the PR once you add that note about the 2 frames setting."). Waits for the author. Every answer there, every push to the branch `pr/performance-1.1.2` (it changes the pull request) needs its own go.
If upstream releases again before it is taken: move the branch to it (conflicts so far: 13 files for 1.1.1, none for 1.1.2). The user will play the version longer (package `pr-perf`: `k2xplay.py --package pr-perf --set= --name pr`).

### How it was made

**The pull request is being put together** (the user: "I think we're good to start submitting the PR, I'd like to add my own personal message/note to it before it's sent. I can add my contact details there."; "let's make sure we include evidence for all of our performance claims and comparisons!"). Sending it needs its own go.
Upstream released **1.1.2** (2d95fd5) the same night: fixes for Tharsis Refinery, the controls and 30 fps; nothing of ours touched. The branch `pr/performance-1.1.2` in `K2XPC-upstream` is based on it (66ae6f2, on the fork since 2026-12-27 with the user's go; each commit compiles, all five suites pass, on Linux it compiles and passes the SPURS suite; the user has not played this very version yet): 23 commits, clean code without our recorder and checking modes, on by default but for `KZ_FRAMES_AHEAD=2`.
Made from `cpu-series-16` of the fork (149b0d5; the local `next/cpu-series-16` is the faulty first form, not to be used), without [[small-textures]] (upstream has its own), and with [[queue-stages]], [[particles-before]], [[decals-first]], [[particles-half]] (with the areas of 884b3d5), [[tick-spread]], [[sound-rays]], [[vertex-vram]] (by itself only with NVIDIA),
the native functions, both changes of the translator, [[spu-clear]] and [[game-stamp-pycache]]. **[Evidence](../docs/data/pull-request-1.1.2/README.md)**: six runs, plain 1.1.2 and the pull request, on eight and six cores and in the first level: 1 % low 93 to 210 standing, 90 to 208 in motion, 81 to 180 shooting; six cores 91 to 147, 88 to 160, 82 to 150; the card 3.0 to 2.4 ms a frame. What each change brings is taken from earlier runs, with their builds named (the user: "Didn't we already capture all the performance data? Do we really need to do 28 runs again?").
The draft with the place for the user's note: `K2XPC-upstream\build\pull-request-1.1.2.md`. The game code links only to a program called `K2XPC.exe`: a copy under another name crashes at the start, so the frame limit set for it cannot be got round that way.

### Before 1.1.2

**Upstream released 1.1.1 on 2026-12-26** (7c32c53; looked through, not built or run by us yet; our `work` is on 1.1.0). A trial merge conflicts in 13 files: make.cmake, pipeline.cpp and .h, state.cpp, texture.cpp, vk.cpp and .h, rsx_main.cpp, runtime.cpp, spu.cpp and .h, spurs.cpp,
rsxreplay.cpp. What it means for us (upstream's own numbers, `docs/NATIVE.md` there):

- **The same functions natively as ours:** both ray functions (wws04, elf04, elf02), skinning, both halves of the light probes ([[rays-native]], [[rays-physics]], [[skin-native]], [[light-probes]]). Theirs replace the function in the finished game module when it is loaded
  (`replace.h`), so **no player has to build the game code again**; ours need a new build. By their table and ours: tree walk 22 to 17 us theirs; ours 24.6 to 10.8 with the shape's byte code [different counts, not comparable directly]. To compare in one build before ours go up. They hold the particles' vertex (50F8)
  and elf13 (8FD0) for not worth it; ours gained there ([[particle-vertex]], [[visible-native]]).
- **Theirs, new for us:** `KZ_LOADS` (a job's program and unread inputs are not copied into the local store any more), whole packets of commands at a time, index lists turned round in one pass (they found keeping lists slower: pages the engine writes to all the time; ours, [[index-keep]], checks and gains), small textures
  shared by content (as [[small-textures]]), fewer wake-ups (as [[wake-few]], which we rejected for the frame times; theirs counts processor time), unpacking on the calling thread, the loading freeze halved, less work for the card in cover with POST EFFECTS RESOLUTION above ORIGINAL (issue 110).
- **Not in it:** the translator is unchanged, so [[regflow-tail-calls]] and [[regflow-interrupts]] are still ours alone. They need a new build of the game code by every player, which upstream avoids: to be said in the pull request.
- Two open pull requests, 131 and 132, both the same, by one person ("Integrate avx1"), no text, with a build folder in them by mistake.

**The author on using the source** (issue 49): "There is no licenses only the compilers have licenses. But the acutal port source is 100 percent free and open to use. I wouldn't mind a credit to K2XPC but thats 100 percent optional. Borrow whatever you want." And on code written with Claude (issue 120):
"claude code is completely fine this project is claude code too." Still no licence file.

## Before (2026-12-24)

**The aim of all our work (the user, 2026-12-23):** "I don't plan to maintain my own version of this, I really just want to submit PRs upstream that improve
performance. The only way I'd take over developement is if it was abandoned." So `main` stays upstream's, and what counts is a clean branch from
`upstream/main` for each improvement, small, with its measurements.

**The user, 2026-12-24:** "If our patches are dependent on reach other to improve performance, we should have more of it and send them together. Even if they're separate PRs, we should maybe note of it and explain why."

**2026-12-26, noon: `cpu-series-16` on the fork is the corrected one** (149b0d5, the user's go: "Yes, you can push and overwrite."). The first form (9f14624) and the older branches `cpu-series` and `cpu-series-15` can end the game in their sixth step when there are many particle systems ([[particle-feeders]]). Not to be sent before [[drop-in-long-play]] is explained.

**State on 2026-12-26: sixteen steps** on 1.1.0 (still the newest). All are on the fork: `cpu-series-16` (the user's go of 2026-12-26; `cpu-series-15` is the same without the last). **Next: the user's play test of package `next-16-steady-tables` and their edits to the text; then the pull request, with a go of its own.** [Data](../docs/data/series-15-2026-12-25.txt).

| | Commit | Second level, standing: average, 1 % / 0.1 % low |
|---|---|---|
| 1 to 8, 10 to 12 | as on the fork | 12: 157, 130 / 124 |
| 9 | [[list-halves]], now up to four parts with blocks of their own | no difference in these views; no fallback while shooting |
| 13 | [[vertex-keep]] and [[index-keep]] | 174, 141 / 133 |
| 14 | [[visible-native]] | no gain alone |
| 15 | [[hzb]] | **221, 180 / 163** |
| 16 | [[program-table]] and [[sets-spread]] | as before; **view swinging, longest frame 20.4 to 8.2 ms** |

- Plain 1.1.0 there: 115, 86 / 80. First level 91 / 80 to 223 / 218. Six cores, second level: 71 / 64 to 152 / 142.
- Every step through pad, text, rsx and spurs, 0 failed; the last one compiled and through the spurs suite on Linux.
- New in the rsx suite: "kept lists". Before, the suite never went on to a second frame, so no list was ever used again in it. It is in `work` too (4e6b41c).
- Draft of the text for the user: `K2XPC-upstream\build\pull-requests-16.md` (the older ones, of twelve and of fifteen, stay beside it).

**Left out, though built** (`next/16-no-particle-wait`, `next/17-half-rate`): [[decals-first]] with [[particles-before]], and [[particles-half]]. In this series they give 4 % standing and nothing in motion; on six cores the average goes from 186 to 204 fps, but the lows stay (152 / 142
and 155 / 142) and the change from frame to frame gets worse, 1.74 to 2.5 ms. They pay in our build, where more has been taken away around them.

[[tick-spread]] (`next/17-tick`) is left out as well: on top of the sixteen one run in each level shows nothing clear (1 % low standing 175 to 179 fps, moving 156 to 150, first level the same).

**What the series still lacks against our build** (second level, 1 % / 0.1 % low): standing 176 / 140 to 203 / 182, moving 153 / 139 to 204 / 181 fps (one run each, H in the data). Which of the following makes that difference on top of the sixteen is not measured.

**Measured one by one on 2026-12-26** ([data](../docs/data/one-by-one-2026-12-26.txt)), taken out of our full set (1 % low 204 / 205 / 179 fps standing, moving, shooting): without [[queue-stages]] 181 / 166 / 155; without [[decals-first]], [[particles-before]] and [[particles-half]] 170 / 174 / 166; without
[[particles-half]] alone 197 / 186 / 173; without [[tick-spread]] 196 / 192 / 174; without [[sound-rays]] 188 / 202 / 185. No clear loss without [[particle-vertex]], [[task-slots]], [[light-probes]]. Better without [[physics-first]]. New and good: [[vertex-vram]]. **So the next steps for the series: queue-stages, then the
particle steps again on top of it, tick-spread, vertex-vram** (the user, 2026-12-26: "I think we should include those fixes, and look at any we set aside"). `KZ_OCCLUSION=2` and `KZ_RING_VRAM`: nothing.

**[[sound-rays]] only from b9a06c1 on**, after a long play test ([[drop-in-long-play]]). **In our build but not in the series yet:** [[particle-vertex]], [[spu-clear]],
[[physics-first]], [[task-slots]], [[light-probes]], [[queue-stages]], [[log-memory]], [[plain-jump]].

**For the next measurement:** one run per setup (the user, 2026-12-25, about 35 queued runs: "Are we retesting changes we already tested? Is there a reason for this set of tests to be so long?"). And compare `fire` only between runs of the same length: it begins where the swinging ends.

**State on 2026-12-24, 21:40.** On the fork: `cpu-series` = **twelve commits** (b33f9ae, `v110/s01` to `s12`; the user's go of the same evening) and `game-stamp` (a051971). The nine of before (18da275) had a race in the early lights
([[lights-early]]: a crash or a freeze) and are replaced.

| | Commit | |
|---|---|---|
| 1 | [[f9-recorder]] | first, as every player has KZ_BUGS set: the numbers of 2 to 10 were taken without it |
| 2 to 10 | the nine of before, with the race closed in 4 | |
| 11, 12 | [[small-textures]], [[textures-stay]] | [data](../docs/data/series-second-half-2026-12-24.txt) |

Each built, through pad, text, rsx and spurs (0 failed), the last one compiled and run through the spurs suite on Linux; four runs of a minute with the view swinging, two of them kept to six cores.

On top of them, on this PC only: `v110/13-no-particle-wait`, `14-tick-spread`, `15-queue-stages` (off), `16-even-pace` (off, [[even-pace]]), `17-pace-log`. Not for upstream yet: 13 and 14 gain little by themselves; 15 gives more but less even
frames without 16; 16 costs 4 to 6 ms of delay and needs a setting, and the user's play first.

The draft for the user to edit, for the twelve as one pull request: `K2XPC-upstream\build\pull-requests.md`.

**The nine, on upstream 1.1.0** (checkout `<workspace>\K2XPC-upstream`; clean code: no recorder, no checking modes, no Card lines; on by default but for step 6):

1. **The series**, branches `v110/1-aside-default` to `v110/9-address-check`, nine commits, each built and through the suites (0 failed), each with its numbers and what it needs. [Data](../docs/data/series-1.1.0-2026-12-24.txt).
2. **`v110/game-stamp`**, by itself ([[game-stamp-pycache]]): the fault is still in 1.1.0.

(The same on 1.0.9: `series/1` to `series/9`, `to-upstream/game-stamp`, [data](../docs/data/series-2026-12-24.txt); the results agree step by step.)

Smoky view, mean of two runs, from step 6 on with `KZ_FRAMES_AHEAD=2`:

| | Step | Average | 1 % low | 0.1 % low | Frame to frame p99 |
|---|---|---|---|---|---|
| | plain 1.1.0 | 140 | 97 | 81 | 3.97 ms |
| 1 | `KZ_ASIDE=1` as the default (upstream's own switch) | 141 | 100 | 90 | 2.52 |
| 2 | [[ray-split]] | 147 | 121 | 113 | 1.90 |
| 3 | [[lights-early]] | 160 | 126 | 116 | 2.16 |
| 4 | [[ray-memory]] | 168 | 130 | 117 | 2.58 |
| 5 | [[particle-feeders]] | 189 | 134 | 120 | 3.24 |
| 6 | [[frames-ahead]] (off by default: a frame of delay) | 192 | 146 | 131 | 2.39 |
| 7 | [[skin-native]] | 182 | 142 | 127 | 1.98 |
| 8 | [[list-halves]] | 215 | 146 | 128 | 3.02 |
| 9 | [[main-waits]], the address check | 219 | 172 | 152 | 1.82 |

- Kept to six cores: average 104 to 187 fps, 1 % low 68 to 140. Without frames ahead the whole gives 219 fps, 1 % low 148.
- **Step 7 looks bad where it stands and is worth it at the end:** in the finished series the 1 % low is better in every run with it, 171 to 175 fps on eight cores, 163 to 181 on six (light view).
- **A second, heavier place** (start of the second level; [data](../docs/data/heavy-level2-2026-12-24.txt)): average 142 to 186 fps, 1 % low 104 to 153, frame to frame p99 3.95 to 1.52 ms. With 1.1.0's LEVEL OF DETAIL at 200 %, as the user plays:
  120 to 150, 92 to 125, 4.14 to 1.65 ms. Runs there repeat within 1 to 3 fps: the better place to measure. The save is kept (`K2X_SAVE=heavy-level2`).
- **The second round is worth more there:** decals with particles before 2 fps, the two-stage queue 5, both 24 on the average (184 to 208), the tick spread the lows (1 % low 158 to 164). The renderer's thread is the limit: busy 4.4 of 4.9 ms for some
  1,830 draws, the card 2.5 ms.
- **Played by the user** (the series on 1.1.0, twelve minutes, two levels, 2026-12-24): no fault in the log. The user: "Nothing looks wrong to me. My play test was pretty good, though the frametime instability still gives a bit of a "juddery" feel.
  Overall the improvement is massive from the upstream repo. There's still a lot of performance on the table." What comes next: [[drawing-thread]].
- **Linux** (1.1.0 has a native version; `linux/include/winlite` stands in for the Windows functions): all compiles, the spurs suite passes there with the series off and on (`tools/linux/all.sh`). Not played there. Two things had to change: `share.h` is
  `pieces.h` (winlite has a `share.h`), and step 9 (see [[main-waits]]).
- **Steps 6, 8 and 9 show no gain by themselves on plain 1.0.9** (two pairs each): each wait hides the next. The ladder on `work` ([data](../docs/data/ladder-2026-12-24.txt)) showed the same order, up and down. The clean series first fell behind it
  from step 5 on, which is how step 9, always on in `work`, was found to matter.
- **One pull request with nine commits**, proposed: from a fork, separate ones would each show all the changes before them.
- A second round, for later: [[decals-first]] with [[particles-before]], [[queue-stages]], [[tick-spread]] (ladder: 218 to 236 fps, the limit; 1 % low 171 to 194). They reach deepest into the transfers and the command queue.
- Drafts of both texts, for the user to edit: `K2XPC-upstream\build\pull-requests.md` (not in git). For the user's play test of exactly this code: `tools/k2xplay.py`.

**Licence** (the user, 2026-12-22): "I imagine we just need to use the same license as upstream, when we get to the point
of submitting PRs, we can figure that out." So our changes take upstream's licence; what that licence is waits for
the first pull request (upstream has none yet).

The fork's purpose is to contribute (its GitHub description, the user's words: "Planning to make contribution to the
project."). Upstream has published nothing on how. Until these are answered, the skill `send-upstream` asks the user at
each step.

Questions for the user (they may have agreed some of this with the upstream author):
1. **Licence.** Upstream has no licence file and GitHub shows none, so its code is all rights reserved by default.
   Under which terms do our changes go in, and may code from elsewhere (MediEvil's port, other open projects) go in at
   all?
2. **Form.** Pull requests against `main`, patches, or something else? One change per pull request? With an entry in
   upstream's `docs\STATUS.md` in its style?
3. **Whose words.** May an agent draft pull request and issue texts, or are they the user's own? Is AI-assisted work
   to be marked?
4. **Our tools.** The fork's description promises "a set of tools that will aid further optimization": which of ours
   (kb `tools/capture`, `tools/etw`, `tools/renderdoc`) are meant for upstream, and where would they live there
   (`tools\bench`)?


- **2026-12-25:** the geometry split of the series takes its parts' blocks from the engine's shared ones, and falls back to one task when there is none ([[list-halves]]). Bring b024a2d over before it is offered; it needs `gcm_map_extra` and
  `mem_alloc_at` from 268eb53.
- **2026-12-25:** the steps after the twelve (`v110/13-no-particle-wait` and on, this PC only) have KZ_PARTICLES_BEFORE on and lack the fix of 3649cfb ([[particles-before]]): bring it over before they are used or offered. The twelve on the fork do not have that change.
## Ruled out

None yet.

## Evidence

- `gh api repos/dodoflump/K2XPC`: `license: null`, created 2026-12-19, 4 forks; `.github` holds only `FUNDING.yml`
  (2026-12-22).
- Upstream's commits are whole releases, `v1.0` to `v1.0.7` from 2026-12-20 to 12-22, by one author.
- 2026-12-22: upstream's `v1.0.7` commit (`b3bdb39`) ends with "Co-Authored-By: Claude Opus 5.6": upstream itself works
  with an AI assistant, which bears on question 3.

**What upstream added since our base** (1.1.3 to 1.2.1), feature by feature, with what is in ours and what it would take: [upstream-features-2026-12-31](../docs/upstream-features-2026-12-31.md).

## Timeline

- 2026-12-22: opened while setting up the knowledge base.
- 2026-12-22: the user: our changes take upstream's licence; settled when the first pull request is near.
- 2026-12-24: the user, on the first three branches: "you can stage everything in advance". Two branches ready, two found not to stand alone.
- 2026-12-24: the series of nine, measured step by step; the first plan (single branches) given up, as three of the nine do nothing alone.
- 2026-12-24: upstream 1.1.0 came out; the user: "Yes you may" (move the series and the stamp fix there, make them work on Linux, measure again). Done.
- **2026-12-28, 20:24 (local; the author's comment of 2026-12-29 01:24 UTC on #133): #146, #147, #148 and #149 are merged.** "They also do more here than you promised": Corinth Sands at 1440p, average of two runs, 177 to 197 standing, 258 to 274 turning. For the rest:
  #151 next: fall back to the old way when video memory runs out (now fatal); he wants to try a 4 GB card and a Steam Deck first. #150: `pace_pause` does not clear `to_show` (corrected on our side), `clock_even` can get ahead (corrected, [[even-clock]]), and
  a menu option, off by default, as it adds a frame of delay. #152 to #154 fit the experimental branch first; for #152: particles one update late even without half rate (33 ms at 30 fps), the tick spread at 30 to 60 fps (**right, and worse than he
  thought**: [[tick-spread]], corrected), `lights_start` uses last frame's arguments and compares afterwards. #153: off by default; lifts, doors, collapsing walls. #155 waits for a release that needs a rebuild anyway. "Feel free to close #133."
  #150 to #153 conflict with his main since the merges: to be rebased. None of this is answered or pushed yet.
- 2026-12-29, upstream 1.1.3 to 1.1.6 read against our pull requests (full report on this PC only): #146 to #149 are in and credited. Of #151 to #155 nothing is in upstream; all still useful. **1.1.5 has its own presenting thread, even step and recognition of an outside limiter: it covers most of #150** (left of it: the second queue, the priorities, the post effects without waiting). A rebase onto 1.1.6: #155 no conflict, #151 one line, #152 three places, #153 and #154 the settings files.
  **Three clashes that Git does not report:** (1) with our two queue threads a flip goes past `pace_take_flip()`: his pacing would be off on 16 threads and more; (2) our native visibility reads the boxes past his fix for issue 164 (pieces of buildings vanish above 100 % LEVEL OF DETAIL); (3) our clock (66D468) and his step (398348) would both correct the game's time. On this PC his pacing is even at the hand-over but not on a G-Sync screen (data/input-latency-2026-12-29.txt). Nothing said to the author yet; the pull requests are on hold.
- **2026-12-29, the user decides:** the open pull requests (#150 to #155) stay as they are, for upstream to pull if it wants them; no more effort goes into moving them to each new release ("They can pull the PRs if they want, but I won't waste further effort on constantly revising them to work with the current version"). The rebase notes above are kept in case that changes.
- 2026-12-29, the user: "Yes, carry on like that": our own branch as the base, single corrections from upstream. Candidates from 1.1.3 to 1.1.6: vanishing pieces of buildings above 100 % LEVEL OF DETAIL (issue 164; our native visibility needs it, too), the crash after the bridge of The Cruiser (156), lines a checkpoint was saved in the middle of (145), SHADOW DISTANCE (160).
- 2026-12-29, licence: upstream has none (looked up again). GitHub's terms (D.5, effective 2026-04-27) let others view and fork a public repository on GitHub, no more; D.6 (contributions under the repository's licence) needs a licence notice, so our merged ones are under none either. Nothing in GitHub's pages about a licence added later. Before any release of our own
  outside of the fork: the author's permission or a licence.
- 2026-12-29: the author's permission from issue 49 kept word for word: [licence-statement](../docs/licence-statement.md).
- 2027-01-02: the state put in front, in a review of all notes.
