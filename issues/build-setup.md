---
id: build-setup
kind: issue
title: "Build and run K2XPC on this PC: toolchain, game files, folder layout, first runs"
state: in progress
priority: high
opened: 2026-12-22
updated: 2026-12-22
cards: []
docs:
  - building-and-tools.md
---
## Now (2026-12-22)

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

Next step: the first launch, with the user's go, of `build/svc/kz2.exe` on the update's EBOOT (as `run.sh` and the Play
scripts do) to see the menu, then a save at the Corinth Sands checkpoint so `tools/bench/sands.py` can give this PC's
first benchmark ([performance-fixes](performance-fixes.md)). After that the package (`make_package.sh`).

Still open for the user:
- Do windowless test runs (`tools/bench/*.py`, which start the game) need a go each time, as every MediEvil launch did?
- `longjmp`: look into it now, or ask upstream whether it passes for them?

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
