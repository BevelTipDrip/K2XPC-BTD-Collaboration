---
id: build-setup
kind: issue
title: "Build and run K2XPC on this PC: toolchain, game files, folder layout"
state: open
priority: high
opened: 2026-12-22
updated: 2026-12-22
cards: []
docs:
  - building-and-tools.md
---
## Now (2026-12-22)

Nothing builds or runs yet; every other work item waits on this one. Found 2026-12-22 (details:
[building-and-tools](../docs/building-and-tools.md#what-this-pc-has-found-2026-12-22)):

- **No clang-cl**: neither VS Build Tools 2022 (17.3, MSVC 14.33) nor 2026 (18.9, MSVC 14.51) has the "C++ Clang tools"
  component; `env.sh` names VS 2022 and MSVC 14.44.35207.
- **No Vulkan SDK** (`C:\VulkanSDK\1.4.363.0` is upstream's default).
- **Game files**: only the USA disc, with its encrypted EBOOT.BIN. Needed: update 1.29 with `USRDIR\EBOOT.elf`
  decrypted, and update 1.28's data (`added_data_ps3.psarc`, `patch_data_ps3`). K2XPC never decrypts; the README names
  PyKG, PS3 Binary Decrypter or RPCS3. The user's to do, from their own copy.
- **Folder layout**: upstream's scripts open `../BCES00081/USRDIR/EBOOT.elf` beside the checkout (the European
  update); ours is `Game Files\BCUS98116-[Killzone2]`.

Next step: the user's choices below; then install the toolchain (with the user's go), build the recompiler, the game
code and the exe, and run upstream's suites for this PC's baseline.

Questions for the user:
1. Install the Clang component into VS Build Tools 2022 (and update it to MSVC 14.44), or point `env.sh` at what is here?
   And the Vulkan SDK 1.4.363.0?
2. Where should build output and captures go: C: (251 GB free), D: (1.9 TB) or H: (6.1 TB)? The capture scripts use
   `K2X_CAPTURES`, default `<workspace>\captures`.
3. Where will update 1.29 and 1.28's data live, and in which layout: upstream's (`../BCES00081/...`, which would need the
   USA folder named for it or the scripts changed) or the package's ("UPDATE AND GAME DATA HERE")?
4. Do windowless test runs (`tools/bench/*.py`) need a go each time, as every MediEvil launch did?

## Ruled out

None yet.

## Evidence

- `vswhere -all`: Build Tools 2026 18.9.12112.369, Build Tools 2022 17.3.32929.385; `VC\Tools\Llvm` absent in both;
  `which clang-cl glslc`: none (2026-12-22).
- `ninja` on the PATH: `%USERPROFILE%\.local\share\retcomm\toolchains\cmake-clang-v1\latest\bin\ninja`.

## Timeline

- 2026-12-22: opened while setting up the knowledge base.
