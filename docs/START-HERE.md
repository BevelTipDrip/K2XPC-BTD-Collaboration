# START HERE

This page points; it does not restate. Read [HOW-DOCS-WORK.md](HOW-DOCS-WORK.md) first.

## The project

**K2XPC** (upstream, github.com/dodoflump/K2XPC, by dodoflump): Killzone 2 for the PS3 recompiled ahead of time to
native x86-64 Windows code, the PPU code and every SPU program, with a Vulkan renderer of its own. Not an emulator.
Approach, conventions and layout: `docs\ARCHITECTURE.md` in the code; what upstream changed and measured, dated:
`docs\STATUS.md`.

**Changes for upstream** are made in a checkout of their own, `<workspace>\K2XPC-upstream` (a git worktree of the same repo, branches `to-upstream/*`; `CODE=K2XPC-upstream sh kb/tools/build.sh ...` builds it, `K2X_EXE=<package>` lets
`tools/k2xauto.py` run it): [upstream-contributions](../issues/upstream-contributions.md).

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

## Current state (2026-12-26)

- **Code:** branch `work` is upstream's 1.1.0 with all our changes, each behind a switch; what is tested and played is built from it (`sh kb/tools/build.sh package`). `main` follows upstream. The series for pull requests is branch
  `cpu-series-16` on the fork (sixteen steps; `cpu-series` with twelve and `cpu-series-15` are older), made in the checkout `<workspace>\K2XPC-upstream`: [upstream-contributions](../issues/upstream-contributions.md).
- **To play it:** `py -3.14 kb/tools/k2xplay.py` (all our switches; `--plain`: upstream's own). To measure it: `tools/k2xauto.py` with a save and view from [test-scenes](test-scenes.md), raw frames, 1 % and 0.1 % lows and the longest frame.
- **For people outside:** [PERFORMANCE.md](PERFORMANCE.md), the whole work in plain words; its tables come from the cards. Plain upstream against ours, second level: 1 % low 86 to 203 fps.
- **Where the work stands:** [gpu-starved](../issues/gpu-starved.md) (what limits the frame), [drawing-thread](../issues/drawing-thread.md) (the index lists were most of it; now shared between that thread and the draw lists), [main-thread-waits](../issues/main-thread-waits.md) (the logic tick, the limit when standing). elf08 is off the list.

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
- 2026-12-25: build and test on the newest upstream version, 1.1.0 ("We should be using 1.1.0 for our builds/testing. You can revert my settings if you'd like, but it'd probably be good to use the newest version."). The user's
  settings are kept: level of detail 200 % is the harder case and what they play.

## Not decided yet

- Whether the dev scripts should find the game from one setting instead of fixed names
  ([dev-game-paths](../issues/dev-game-paths.md)).
- Upstream's licence and rules for contributions, when the first pull request is near
  ([upstream-contributions](../issues/upstream-contributions.md)).
