# START HERE

This page points; it does not restate. Read [HOW-DOCS-WORK.md](HOW-DOCS-WORK.md) first.

## The project

**K2XPC** (upstream, github.com/dodoflump/K2XPC, by dodoflump): Killzone 2 for the PS3 recompiled ahead of time to
native x86-64 Windows code, the PPU code and every SPU program, with a Vulkan renderer of its own. Not an emulator.
Approach, conventions and layout: `docs\ARCHITECTURE.md` in the code; what upstream changed and measured, dated:
`docs\STATUS.md`.

**A second checkout**, `<workspace>\K2XPC-upstream` (a git worktree of the same repo), was made for the changes for upstream; `CODE=K2XPC-upstream sh kb/tools/build.sh ...` builds it. The packages that are played and measured lie in its
`build/package`, and `K2X_EXE=<package>` lets `tools/k2xauto.py` run one: [upstream-contributions](../issues/upstream-contributions.md).

**This fork** (github.com/BevelTipDrip/K2XPC-BTD-Collaboration, public). Its purpose, in the user's words on GitHub:
"Planning to make contribution to the project. I have some additional performance fixes, and a set of tools that will
aid further optimization and features (DLSS, FSR, Frame generation, hooks for graphics mods, etc)". One work item each:
[queue.md](queue.md).

## Read in this order

1. [HOW-DOCS-WORK.md](HOW-DOCS-WORK.md), then this page, then the work queue: [queue.md](queue.md).
2. Before editing code: `kb.py file <path>`, the cards it names, and [LANDMINES.md](../changes/LANDMINES.md).
   Upstream's conventions: `docs\ARCHITECTURE.md` (an unimplemented instruction or import fails loudly, never a silent
   stub; guest memory stays big-endian; `hooks.txt` and how hooks are added: `docs\BUILD.md`).
3. Before committing: [commits-and-branches.md](commits-and-branches.md).
4. Before building, running or measuring: [building-and-tools.md](building-and-tools.md) and the skill for the job
   (`skills/`: build-ab, frame-jitter-capture, gpu-profiling, hang-crash-capture, native-diagnostics, renderdoc-replay).
5. Before anything goes to upstream: the skill `send-upstream`.

## Current state (2027-01-02)

- **Code:** our line is branch `release/btd-0.3` (5c1535b, **on this PC only until 0.3.0 goes out**); what it is made on, `feature/sound-rays-new` (a008f08), is on the fork: `release/btd-0.2`, then physics-lock, present-mode, blocks-sooner, sounds-in-turns, reader-rests, particles-each-frame, soldiers-apart, sound-rays-new. It is made from
  K2XPC 1.1.2 with parts of 1.1.3 to 1.2.1. It is checked out in `<workspace>/K2XPC-line` (since 2027-01-02; before that in a temporary folder); game code, saves and the older builds are in `<workspace>/K2XPC-BTD-Collaboration`. `kb.json`'s `code_line` names it. What is on by itself: its `runtime/src/defaults.cpp`. `work` (28 December) is contained in it, `main` is upstream's 1.0.9: both are old.
- **The user has this version** since 2027-01-02, 03:45: on the PC package `play-names`, on the Steam Deck the app in `~/Applications`. The last release is 0.2.0; **0.3.0 is ready, not published** ([first-release](../issues/first-release.md)).
- **To play it on the PC:** `py -3.14 kb/tools/k2xplay.py` (`--test` is the same; `--work`: the build of 28 December with the switches of that time).
- **To measure it on the PC:** `py -3.14 kb/tools/k2xauto.py run NAME ...`, which starts the same version; another one with `K2X_EXE=<folder of the package>` (a new build goes to `<workspace>/K2XPC-upstream/build/package/test-skin`).
- **On the Deck:** `K2X_DECK=agreed py -3.14 kb/tools/k2xdeck.py run NAME ... --wait 7200`, only for a series the user has agreed to. Saves, routes and **how runs are compared**: [test-scenes](test-scenes.md).
- **Where the work stands:** [giant-ticks](../issues/giant-ticks.md) (the logic tick and what follows it), [deck-battle](../issues/deck-battle.md) (the processor is the Deck's limit), [drawing-thread](../issues/drawing-thread.md),
  [spu-work-on-the-gpu](../issues/spu-work-on-the-gpu.md), [deck-pacing](../issues/deck-pacing.md). What else is open, most valuable first: [open-threads](open-threads.md). How our work is reviewed: [review](review.md).
- **Upstream:** no pull request of ours is open (150 to 155 withdrawn 2027-01-02), none is planned for a while ([upstream-contributions](../issues/upstream-contributions.md)). **For people outside:** [PERFORMANCE.md](PERFORMANCE.md).

## Decisions (the user)

- 2026-12-22: the documentation is the system of another of the user's projects ("the exact same system"); MediEvil's
  skills and tools are to be used here; both projects are read only.
- 2026-12-22: install the C++ Clang component and the Vulkan SDK ("Yes you can install the Clang component and the Vulkan
  SDK"); lay the game files out the way the port wants ("move things around to reflect whatever the port wants").
- 2026-12-22: branch `kb` is pushed to the public fork ("as long as there's no private information, you can push it to a
  branch on the same fork on my github"): [fork-hosting](../issues/fork-hosting.md).
- 2026-12-22: our changes take upstream's licence ("we just need to use the same license as upstream, when we get to the
  point of submitting PRs, we can figure that out"): [upstream-contributions](../issues/upstream-contributions.md).
- 2026-12-22: performance work starts with profiling and testing; the user has "some easy wins" in mind
  ([performance-fixes](../issues/performance-fixes.md)).
- 2026-12-22: take in 1.0.7; keep a player build and a development build apart ("We should also mantain a player build folder and a dev build folder so these can be built/run seperately."):
  [Two builds](building-and-tools.md#two-builds-2026-12-22).
- 2026-12-22: windowless runs need the user's go too, because background work skews a performance check or
  troubleshooting (AGENTS.md). The user sets up the first run of the game themselves.
- 2026-12-22: performance is judged by the 0.1 % and 1 % lows and frame-to-frame stability, never by averages ("the
  average, especially in these early stages, is deceptive. We want to look at .1% lows, and general frame stability, not
  averages."): per-frame data first (`KZ_TRANSFERS`, `KZ_FRAMES`, `kb/tools/k2xframes.py`), the slowest frames against
  typical ones; 600-frame log lines are context only ([gpu-half-busy-uneven-frames](../issues/gpu-half-busy-uneven-frames.md)).
- 2026-12-25 (overturned 2026-12-29, next line): build and test on the newest upstream version, 1.1.0 ("We should be using 1.1.0 for our builds/testing. You can revert my settings if you'd like, but it'd probably be good to use the newest version."). The user's
  settings are kept: level of detail 200 % is the harder case and what they play.
- 2026-12-29: the pull requests stay as they are and are not moved to new releases; our own line is the base, with single corrections from upstream ("Yes, carry on like that"): [upstream-contributions](../issues/upstream-contributions.md).
- 2027-01-02: the pull requests (150 to 155) are withdrawn, and none is planned for a while ("I don't plan on doing that for awhile").
- 2026-12-29 to 2027-01-01: releases of our own for people to test, 0.1.0, 0.1.1 and 0.2.0: [first-release](../issues/first-release.md).
- 2027-01-01: the Deck's sleep is never blocked and its sleep timer stays on; the user is told when to wake it: [test-scenes](test-scenes.md).

## Not decided yet

- Whether the dev scripts should find the game from one setting instead of fixed names
  ([dev-game-paths](../issues/dev-game-paths.md)).
- Upstream has no licence file (looked up 2027-01-02). What its author wrote in public on using the source: [licence-statement](licence-statement.md).
