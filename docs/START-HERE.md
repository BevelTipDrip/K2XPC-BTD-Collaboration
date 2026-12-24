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

## Current state (2026-12-22)

- Code: `main` is upstream's `main` at K2XPC 1.0.6 (`f6c7467`), with no changes of ours. Remote `upstream` added the
  same day, its push address `DISABLED`. Upstream released 1.0.7 the same evening (`b3bdb39`, 36 files); taken in
  the same day (a fast-forward; the suites as before).
- **Built on this PC** (2026-12-22): upstream's exact toolchain installed (VS 2022 17.14, clang-cl 19.1.5, Vulkan SDK
  1.4.363.0); `sh kb/tools/build.sh` makes `kz2.exe` and the game module in about a minute; pad, text, renderer and
  services pass with upstream's counts, `longjmp` fails ([building-and-tools](building-and-tools.md#tests)). The game
  files are the Trilogy's USA disc and both updates, laid out as the port wants; no map packs. Not yet: the first
  launch (the user sets it up) and a benchmark: [build-setup](../issues/build-setup.md).
- Knowledge base set up the same day, a copy of another of the user's (tools tested: 15 of 15). MediEvil's six skills and its
  capture and ETW tools are carried over, not yet run on K2XPC:
  [study-medievil-tools](study-medievil-tools.md), [medievil-tooling](../issues/medievil-tooling.md).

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

## Not decided yet

- Whether the dev scripts should find the game from one setting instead of fixed names
  ([dev-game-paths](../issues/dev-game-paths.md)).
- Upstream's licence and rules for contributions, when the first pull request is near
  ([upstream-contributions](../issues/upstream-contributions.md)).
