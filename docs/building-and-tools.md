# Building, running and tools

**Nothing has been built or run on this PC yet** (2026-12-22). The recipe is upstream's, `docs\BUILD.md` in the code;
this page holds what is particular to this PC. The steps to a first build: [build-setup](../issues/build-setup.md).

## Upstream's recipe, in short

From Git Bash in the code checkout: `. ./env.sh` (puts clang-cl, CMake and Ninja of VS 2022 Build Tools on the PATH),
build `tools/ppurecomp`, run it on the update's `EBOOT.elf` into `generated/ppu`, `tools/nidgen.py`, then
`cmake -S . -B build/rel -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl` and `bash run.sh`.
The player's package: `tools/package/make_package.sh` (a `-DK2XPC_PACKAGE=ON` build into `build/package/K2XPC`; needs
`build/toolchain` from `tools/package/get_toolchain.sh`). Renderer tests: `bash tests/rsx/run.sh`. Use dash-style flags
with clang-cl from Git Bash (it rewrites `/flags` into paths).

## What this PC has (found 2026-12-22)

| Needed (upstream) | Here | |
|---|---|---|
| VS 2022 Build Tools with clang-cl, CMake, Windows SDK; `env.sh` names MSVC `14.44.35207`, SDK `10.0.26100.0` | VS Build Tools 2022 17.3 (MSVC 14.33.31629) and VS Build Tools 2026 18.9 (MSVC 14.51.36231), CMake and Ninja in both; SDK 10.0.26100.0 | **no clang-cl** in either (no `VC\Tools\Llvm`); `env.sh`'s MSVC version is in neither |
| Vulkan SDK (`VULKAN_SDK`, default `C:/VulkanSDK/1.4.363.0`; `glslc`) | none | **missing** |
| Python 3 (`python`) | `python` is 3.8.10; `py -3.14` is 3.14.6 | upstream's tools are not tried on 3.8 |
| The game: disc (BCES00081, BCUS98116 or BCAS20066), update 1.29 with `USRDIR\EBOOT.elf` decrypted, update 1.28's data | the USA disc of the Killzone Trilogy (v1.01) and both updates, decrypted and extracted by the user on 2026-12-22: [Game files](#game-files) | complete; the map packs are not there (they are optional) |
| Capture tools | WPR and xperf (Windows Performance Toolkit), cdb, RenderDoc, Nsight Graphics 2026.3.1, Nsight Systems 2026.5.1, PresentMon 2.5.1 (`C:\mgspf_tools\pw\presentmon`, MGS2-Lab's, used read only) | present |

The user's PC (MediEvil memory, 2026-12-13): Ryzen 7 7800X3D, 64 GB, RTX 4090; display AW3225QF, 4K 240 Hz.
Upstream's measurements are on an RTX 3080 and i7-13700KF (README), so its numbers are not ours.

## Things to know before building or running

- **`ninja` on the PATH is not Visual Studio's** but `%USERPROFILE%\.local\share\retcomm\toolchains\cmake-clang-v1`;
  always source `env.sh` first. In MediEvil a bare `ninja` from Git Bash reconfigured with a broken clang.
- Upstream's scripts find the game through fixed names beside the code checkout: [Game files](#game-files).
- The code path has spaces. Upstream's own is `port/` [inferred from BUILD.md]; whether every script copes is not tried.
- Upstream keeps a copy before each change: `build/snapshots/install-before-<change>` (STATUS.md). Do the same.
- Messages go to `last_run.log` beside the Play script; a crash ends with a `FATAL ...` line there
  (`runtime/src/runtime.cpp`).
- The exe is linked with `-DEBUG` (a PDB, CMakeLists.txt), so debuggers and xperf name its functions; MediEvil's was
  DWARF and needed llvm-symbolizer.

## Tests

Upstream's suites, each `tests/<suite>/run.sh`: `services`, `rsx` (renderer), `text`, `pad`, `spurs`, `ppu`, `post`,
`longjmp`. Upstream's counts on 2026-12-22 (STATUS.md): renderer 292, services 23,026, text 230, pad 25,928, none
wrong; `services`' `ring` (audio) fails 5 checks when every core is overloaded. Our first run gives this PC's baseline.

## Tools

- **Upstream's** `tools\bench\` (82 files on 2026-12-22): game drivers (`sands.py`, the Corinth Sands benchmark;
  `section.py`, `missions.py`, `skirmish.py`), readers of the runtime's own traces (`prof.py` for `KZ_SAMPLE`, `tl.py`
  and `chart.py` for `KZ_TIMELINE`, `pace.py` for `KZ_PRESENT_LOG`), and many single-issue scripts. Line 1 of each says
  what it does: `grep -m1 "^#" tools/bench/*.py`. Also `tools\shaders`, `tools\post`, `tools\versions`,
  `tools\debug`.
- **Ours**, in this kb: `tools/kb.py` and the hooks (HOW-DOCS-WORK.md); `tools/capture/` (WPR, PresentMon, cdb) and
  `tools/etw/` (ETW analysis), from MediEvil: [study-medievil-tools](study-medievil-tools.md). Run them from here,
  never from MediEvil's folder.

## Game files

How the runtime finds the game (`fs_init` in `runtime/src/fs.cpp`): it is given the update's `USRDIR\EBOOT.elf`. The update
folder is what a PS3 keeps in `/dev_hdd0/game/<TITLE_ID>`: 1.28 installed, then 1.29 over it, so its `USRDIR` holds 1.29's
EBOOT and 1.28's `added_data_ps3.psarc` and `patch_data_ps3\` (else it stops: "your 1.29 folder needs update 1.28's
data"). The disc is `KZ_DISC`, or else a folder **beside the update** whose `PS3_GAME\PARAM.SFO` has the same title ID.
Map packs: `dlc_1_data_ps3.psarc` to `dlc_9`, decrypted, in the update's `USRDIR` or the disc's `PS3_GAME\USRDIR`, or
`KZ_DLC_N=file`. The package's launcher instead scans its folder "UPDATE AND GAME DATA HERE" for folders of any name.

Laid out that way on 2026-12-22 (the user: "move things around to reflect whatever the port wants"):

| Path | What |
|---|---|
| `Game Files\BCUS98116-[Killzone2]` | the disc (Trilogy, Killzone 2 v1.01): `PS3_GAME` (with the user's decrypted 1.01 `EBOOT.elf`), `PS3_EXTRA`, `PS3_UPDATE` (the console's system update) |
| `Game Files\BCUS98116` | the update: 1.28's folder with 1.29's `PARAM.SFO`, `EBOOT.BIN` and decrypted `EBOOT.elf` put over it; 737 files in `patch_data_ps3` |
| `Game Files\Update packages` | the two original `.pkg` files, and the two files of 1.28 that 1.29 replaced |
| `<workspace>\BCES00081` | **junction** to `Game Files\BCUS98116`: upstream's 35 dev scripts and suites open `../BCES00081/USRDIR/EBOOT.elf` |
| `<workspace>\Killzone 2  BCES00081` (two spaces) | **junction** to the disc: the disc beside that update, and the name six scripts open directly (`run.sh`, `tests/text/run.sh`, `tools/bench/levelscript.py`, ...) |

The junctions carry upstream's European names but hold the USA copy; the runtime goes by the title ID in `PARAM.SFO`
(BCUS98116), not by folder names. Checked by simulating `fs_init`'s rules on both paths (not run). Removing a junction
(`rmdir`) leaves its target alone. Making the dev scripts take the game's place from one setting instead would remove
the need for them: [dev-game-paths](../issues/dev-game-paths.md).

`PS3_EXTRA` is the Trilogy's extra content: `D000` is Killzone HD (NPUA80856, the first game; its archive still
encrypted) and `D001` the Trilogy's digital manual (NPUO70236). Neither is a Killzone 2 map pack: the disc's archive
holds multiplayer levels 01 to 08, 1.28's added data none, and the packs are levels 09 to 14 (`docs\K2XPC.md`, "Map
packs"; listed with `tools/psarc/psarc.py`, 2026-12-22).

## Disk layout

| Path | What |
|---|---|
| `<workspace>\K2XPC-BTD-Collaboration` | the fork (28 MB); `build\`, `generated\`, `gamedata\` are git-ignored |
| `<workspace>\kb` | this knowledge base (worktree of branch `kb`) |
| `<workspace>\Game Files` | the user's game files (16 GB): [Game files](#game-files); never in git |
| `<workspace>\BCES00081`, `<workspace>\Killzone 2  BCES00081` | junctions for upstream's scripts: [Game files](#game-files) |
| `<workspace>\captures` | captures and traces (`tools/capture`; `K2X_CAPTURES` moves them) |

Build output stays where upstream puts it, `build\` in the code checkout (git-ignored). Free on 2026-12-22: C: 247 GB,
D: 1.9 TB, H: 6.1 TB; move captures with `K2X_CAPTURES` if C: fills. `H:\Backups` belongs to the MediEvil backups: do
not touch it.
