---
id: build-setup
kind: issue
title: "Build and run K2XPC on this PC: toolchain, game files, folder layout, first runs"
state: done
priority: high
opened: 2026-12-22
updated: 2027-01-02
cards: []
docs:
  - building-and-tools.md
---
## Now (2027-01-02): done

K2XPC is built, played and measured on this PC since 2026-12-22; three releases were made here. How: [building-and-tools](../docs/building-and-tools.md); the current version: [START-HERE](../docs/START-HERE.md).
Left over: upstream's `longjmp` suite fails here (100,000 of 100,000, found 2026-12-22), and whether it does for upstream is not known: [open-threads](../docs/open-threads.md).

## Before (2026-12-22)

**Built, and upstream's suites run** on this PC; the game not yet started. Details and numbers:
[building-and-tools](../docs/building-and-tools.md#our-build-2026-12-22).

Done 2026-12-22, after the user's answers ("Yes you can install the Clang component and the Vulkan SDK"; "move things
around to reflect whatever the port wants"):
- **Toolchain**: VS Build Tools 2022 updated 17.3 -> 17.14.47 (MSVC 14.44.35207, `env.sh`'s, with 14.33 kept side by
  side) with the C++ Clang tools (clang-cl 19.1.5, upstream's); Vulkan SDK 1.4.363.0 in upstream's default place. The
  clang and Vulkan tools the user remembered are MSYS2's and retcomm's MinGW builds, not usable here.
- **Game files**: the update as a PS3 leaves it (`Game Files\BCUS98116`: 1.28, then 1.29 over it) beside the disc; two
  junctions with upstream's European names for its dev scripts ([dev-game-paths](dev-game-paths.md)). No map packs:
  the Trilogy's extra content is Killzone HD and a manual.
- **Build**: `sh kb/tools/build.sh` (all of upstream's steps, 58 s to 2 min).
- **Suites**: pad, text, renderer and services give upstream's exact counts with 0 failed; spurs 4,105, 0 failed;
  **longjmp fails** 100,000 of 100,000 (found; not among the suites upstream reports, so not known to be ours).

First run (the user, 2026-12-22): `build\svc\kz2.exe` started alone opened the launcher, which found the game, update
1.29, 1.28's data (no DLC) and "Decrypted and matching", then "Building the game code failed. this K2XPC is incomplete:
...\build\svc\tools/ppurecomp.exe is missing". **Confirmed** in `main.cpp`: alone, the exe is the launcher, whose game
build needs the player package beside it; with the EBOOT as its argument it skips the launcher and uses the game module
CMake built ([Running the game](../docs/building-and-tools.md#running-the-game)).

Then (2026-12-22, the user: take in 1.0.7, and "We should also mantain a player build folder and a dev build folder so these can be built/run seperately."): `main` is 1.0.7, the suites as
before; the development build (`build\svc`) and the player build (`build\package\K2XPC`, `sh kb/tools/build.sh
package`) exist side by side ([Two builds](../docs/building-and-tools.md#two-builds-2026-12-22)).

Next step: the user's first run, with either build: `kb\tools\play-dev.cmd`, or the player build's `K2XPC.exe` (CHOOSE
FOLDER, BUILD GAME CODE, PLAY). Then a save at the Corinth Sands checkpoint for `tools/bench/sands.py`
([performance-fixes](performance-fixes.md)).

Still open: `longjmp`, looked into now or asked of upstream.

Decided (the user, 2026-12-22): windowless runs need a go each time, "because if it's a performance check or and kind
of troubleshooting, background work could disrupt it and skew the results" (AGENTS.md). The suites run on 2026-12-22
were run before that answer, while the user was not measuring.

## Ruled out

None yet.

## Evidence

- `vswhere -all`: Build Tools 2026 18.9.12112.369, Build Tools 2022 17.3.32929.385; `VC\Tools\Llvm` absent in both;
  `which clang-cl glslc`: none (2026-12-22).
- `ninja` on the PATH: `%USERPROFILE%\.local\share\retcomm\toolchains\cmake-clang-v1\latest\bin\ninja`.

- 2026-12-22, after the installs: `vswhere`: Build Tools 2022 17.14.47; `VC\Tools\MSVC`: 14.33.31629, 14.44.35207;
  `VC\Tools\Llvm\x64\bin\clang-cl.exe --version`: 19.1.5; `C:\VulkanSDK\1.4.363.0\Bin\glslc.exe`: shaderc v2026.4;
  machine `VULKAN_SDK` = `C:\VulkanSDK\1.4.363.0`. The installer refuses `--passive` unless started elevated (exit
  5007: "Commands with --quiet or --passive should be run elevated from the beginning").
- 2026-12-22: PARAM.SFO titles: `PS3_GAME` "Killzone 2" BCUS98116 01.01; `PS3_EXTRA\D000` NPUA80856 "KILLZONE";
  `PS3_EXTRA\D001` NPUO70236 "Killzone Trilogy - Manual (Digital)"; the updates BCUS98116 01.28 and 01.29.
  `tools/psarc/psarc.py ... list`: the disc's `data_ps3.psarc` has `mp_level_01` to `_08`, 1.28's `added_data_ps3.psarc`
  none of `_09` to `_16`.
- 2026-12-22, run: suites as in [building-and-tools](../docs/building-and-tools.md#tests);
  [suites-2026-12-22.txt](../docs/data/suites-2026-12-22.txt).

## Timeline

- 2026-12-22: opened while setting up the knowledge base.
- 2026-12-22: the user's answers; toolchain installed, game files laid out, first build, suites run.
- 2026-12-22: the user: windowless runs need a go; the user sets up the first run.
- 2026-12-22: first run: the launcher of the development build cannot build the game code (no package).
- 2026-12-22: 1.0.7 taken in; the player build made beside the development build; `kb/tools/build.sh package`.
- 2026-12-22: the user moved the update into the disc folder ("the files were set up wrong, but the developers instructions are needlessly confusing lol. I just had to drag
the BCUS98116 folder you made into BCUS98116-[Killzone2]"); junction `BCES00081` repointed to it.

- 2027-01-02: closed, in a review of all notes.
