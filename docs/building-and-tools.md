# Building, running and tools

**Built and played on this PC since 2026-12-22.** Which version is the current one and how it is started and measured: [START-HERE](START-HERE.md), "Current state". For the Steam Deck: [steam-deck](steam-deck.md).
The recipe is upstream's, `docs\BUILD.md` in the code; this page holds what is particular to this PC and what BUILD.md
leaves out. Much of it was written on 2026-12-22: numbers and versions are of that day unless dated.

**The package the user plays (found 2027-01-02):** `K2XPC-upstream\build\package\play-names`. Its `K2XPC.exe` is `K2XPC-upstream\build\pkg\K2XPC.exe` (CMake: `K2XPC_PACKAGE` on, so our switches are on by themselves; `KZ_PLAYER` off, so the
recorder is in it); only the exe is swapped, the older ones lie beside it as `K2XPC.before-*.exe`. `test-skin` beside it holds the same exe and is for runs by script. `build\package\K2XPC` in `K2XPC-BTD-Collaboration` is of 28 December.

## Upstream's recipe, in short

From Git Bash in the code checkout: `. ./env.sh` (puts clang-cl, CMake and Ninja of VS 2022 Build Tools on the PATH),
build `tools/ppurecomp`, run it on the update's `EBOOT.elf` into `generated/ppu`, `tools/nidgen.py`, then
`cmake -S . -B build/rel -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl` and `bash run.sh`.
The player's package: `tools/package/make_package.sh` (a `-DK2XPC_PACKAGE=ON` build into `build/package/K2XPC`; needs
`build/toolchain` from `tools/package/get_toolchain.sh`). Renderer tests: `bash tests/rsx/run.sh`. Use dash-style flags
with clang-cl from Git Bash (it rewrites `/flags` into paths).

## Two builds (2026-12-22)

The user, 2026-12-22: "We should also mantain a player build folder and a dev build folder so these can be built/run seperately." Upstream's layout already keeps them apart:

| | Development build | Player build |
|---|---|---|
| Folder | `build\svc` (CMake) | `build\package\K2XPC` (made from `build\pkg`, profile-guided) |
| Program | `kz2.exe`, started on the EBOOT by `kb\tools\play-dev.cmd` | `K2XPC.exe`, the launcher, as players get it |
| Game code | `k2xpc_game.dll`, built by CMake | built by the launcher into `game\` (BUILD GAME CODE) |
| Settings, saves, shader cache | `userdata\` in the code folder | the package's own `userdata\`, `k2xpc.cfg` |
| Make it | `sh kb/tools/build.sh` | `sh kb/tools/build.sh package` |

`package` fetches upstream's toolchain once (`tools/package/get_toolchain.sh`: LLVM 19.1.5 and Python 3.12.10, signature
and checksums checked; 817 MB of downloads kept in `build\downloads`), runs `make_package.sh` into a new folder, and
moves the player's own things (`userdata`, `game`, `k2xpc.cfg`, `UPDATE AND GAME DATA HERE`: what upstream's updater
never writes) from the old package into it; the old one stays as `build\package\K2XPC.previous`. Tested 2026-12-22 with
a marker file in `userdata`: kept. A first package takes about a minute, a repackage with nothing changed 2 s. The
package is 176 MB. Not while K2XPC runs.

**When the game code must be built again** (`game_build.cpp`, `stamp_of`): the launcher compares `game\k2xpc_game.stamp`
with a SHA-256 of the EBOOT's segments, the game link version, every file under the package's `sdk\` and `tools\`, and
the bundled clang-cl and lld-link. `K2XPC.exe` is not in it: a change to the runtime alone (the renderer, the
experiments' switches) needs no new game code; one to the recompilers, `tools\hooks.txt`, the SDK headers or library,
the export list or the compiler does. Until 2026-12-22 the build's Python wrote `__pycache__` into `tools\` and the
stamp counted it, so every new package asked for a build for nothing (card
[game-stamp-pycache](../changes/launcher/game-stamp-pycache.md), on `feature/gpu-data-paths`). The same build from the
command line, without the launcher, needs the disc named when the update folder is inside it:
`set KZ_DISC=<the disc folder>`, then `build\package\K2XPC\K2XPC.exe --build-game <update>\USRDIR\EBOOT.elf` (70 s on
this PC, 555 files, 4,695 pipelines).

### The development build's steps

`sh kb/tools/build.sh` from `<workspace>` in Git Bash runs upstream's steps in order: the PPU recompiler (built, then run
on the update's EBOOT into `generated/ppu`), `nidgen.py`, the SPU recompiler (`tools/spurecomp/run.sh`, which BUILD.md
does not mention), the shaders (`tools/shaders/extract.py` and `pack.py`, from GRAPHICS.md), then CMake and Ninja for
`kz2` and `k2xpc_game` in `build/svc`. One step alone: `generate`, `shaders`, `configure`, `build [TARGET ...]`; another
build folder: `B=rel`. Upstream's scripts call `python`; the script puts the newest `py -3` (3.14.6) first, since the
`python` on the PATH is 3.8.

| Step, first run 2026-12-22 | Time | Result |
|---|---|---|
| PPU recompiler, built and run | 12 s | `generated/ppu`: 360 files, 163 MB of C++ |
| `nidgen.py` | 1 s | `runtime/src/nid_names.inc` identical to upstream's: the USA 1.29 EBOOT gives the same table |
| SPU recompiler | 21 s | `generated/spu` |
| Shaders | 12 s | `gamedata/shaders/programs.bin`, 4.6 MB |
| CMake and Ninja | 76 s | `build/svc/kz2.exe` 3.9 MB, `build/svc/k2xpc_game.dll` 60 MB; 481 warnings, all in upstream's code |

Whole run 2 minutes; the script again, all steps, 58 s (1.0.7: 61 s). Disk: `generated` 202 MB, `build\svc` and the rest
of the development build 244 MB, `gamedata` 11 MB.

## What this PC has (found 2026-12-22)

| Needed (upstream) | Here | |
|---|---|---|
| VS 2022 Build Tools with clang-cl, CMake, Windows SDK; `env.sh` names MSVC `14.44.35207`, SDK `10.0.26100.0` | VS Build Tools 2022 **17.14.47** (updated from 17.3 on 2026-12-22, the user's go): MSVC 14.44.35207, with 14.33.31629 kept side by side; C++ Clang tools, clang-cl **19.1.5** (also `lld-link`, `llvm-lib`, `llvm-profdata`, `llvm-rc`). VS Build Tools 2026 18.9 (MSVC 14.51) untouched; SDK 10.0.26100.0 | as `env.sh` and upstream's LLVM 19.1.5 |
| Vulkan SDK (`VULKAN_SDK`, default `C:/VulkanSDK/1.4.363.0`; `glslc`) | **1.4.363.0** in `C:\VulkanSDK\1.4.363.0` (installed 2026-12-22, LunarG's installer, signature checked); `VULKAN_SDK` set for the machine | as CMakeLists' default |
| Python 3 (`python`) | `python` is 3.8.10; `py -3.14` is 3.14.6 | upstream's tools are not tried on 3.8 |
| The game: disc (BCES00081, BCUS98116 or BCAS20066), update 1.29 with `USRDIR\EBOOT.elf` decrypted, update 1.28's data | the USA disc of the Killzone Trilogy (v1.01) and both updates, decrypted and extracted by the user on 2026-12-22: [Game files](#game-files) | complete; the map packs are not there (they are optional) |
| Capture tools | WPR and xperf (Windows Performance Toolkit), cdb, RenderDoc, Nsight Graphics 2026.3.1, Nsight Systems 2026.5.1, PresentMon 2.5.1 (`C:\mgspf_tools\pw\presentmon`, MGS2-Lab's, used read only) | present |

Also on this PC, and **not** usable for K2XPC: MSYS2's CLANG64 (clang 23.1.3, `glslc`, Vulkan headers; MediEvil's
build) and retcomm's clang 22.1.8. Both are MinGW (GNU ABI); K2XPC needs clang-cl with the MSVC ABI and the LunarG
SDK's layout (`Lib\vulkan-1.lib`, validation layers). Found 2026-12-22 by the user's question.

The user's PC (MediEvil memory, 2026-12-13): Ryzen 7 7800X3D, 64 GB, RTX 4090; display AW3225QF, 4K 240 Hz.
Upstream's measurements are on an RTX 3080 and i7-13700KF (README), so its numbers are not ours.

## Things to know before building or running

- **`ninja` on the PATH is not Visual Studio's** but `%USERPROFILE%\.local\share\retcomm\toolchains\cmake-clang-v1`;
  always source `env.sh` first. In MediEvil a bare `ninja` from Git Bash reconfigured with a broken clang.
- Upstream's scripts find the game through fixed names beside the code checkout: [Game files](#game-files).
- The code path has spaces (upstream's own is `port/` [inferred from BUILD.md]); the whole build and six suites ran
  with it (2026-12-22).
- Upstream keeps a copy before each change: `build/snapshots/install-before-<change>` (STATUS.md). Do the same.
- Messages go to `last_run.log` beside the Play script; a crash ends with a `FATAL ...` line there
  (`runtime/src/runtime.cpp`).
- The exe is linked with `-DEBUG` (a PDB, CMakeLists.txt), so debuggers and xperf name its functions; MediEvil's was
  DWARF and needed llvm-symbolizer.

## Tests

Upstream's suites, each `tests/<suite>/run.sh`: `services`, `rsx` (renderer), `text`, `pad`, `spurs`, `ppu`, `post`,
`longjmp`. Headless; `services` and `spurs` run the game's code in a test harness, muted. This PC's baseline, run
2026-12-22 on 1.0.6 (`f6c7467`) and again on 1.0.7 (`b3bdb39`), the same but for `spurs`, which 1.0.7 extends
(summaries: [1.0.6](data/suites-2026-12-22.txt), [1.0.7](data/suites-2026-12-22-v1.0.7.txt)):

| Suite | Upstream (STATUS.md, 2026-12-22) | Here | Time (first run) |
|---|---|---|---|
| pad | 25,928 | 25,928 checks, 0 failed | 2 s |
| text | 230 | 230 cases, 0 wrong | 10 s |
| rsx (renderer) | 292 | 292 checks, 0 failed; the `KZ_NO_EDS`, `KZ_D32`, `KZ_NO_CONDITIONAL` variants pass; 905 vertex and 2,724 fragment programs of our `programs.bin` run, 0 wrong; 0 validation errors | 37 s |
| services | 23,026 | 23,026 checks, 0 failed | 39 s |
| spurs | not reported | 1.0.6: 4,105 checks, 0 failed; 1.0.7: 8,760,959 checks, 0 failed (1.0.7 adds 21 lines to `tests/spurs/test.cpp`) | 131 s |
| longjmp | not reported | **fails 100,000 of 100,000** (`FAIL at 0: r3 2A ...`; the recompiler reports one of the two functions "do not restore all they should"); whether it fails for upstream too: unknown. The same on 1.0.7 | 2 s |
| ppu, post | | not run yet | |

Upstream notes that `services`' `ring` (audio) fails 5 checks when every core is overloaded.

## Tools

- **Upstream's** `tools\bench\` (82 files on 2026-12-22): game drivers (`sands.py`, the Corinth Sands benchmark;
  `section.py`, `missions.py`, `skirmish.py`), readers of the runtime's own traces (`prof.py` for `KZ_SAMPLE`, `tl.py`
  and `chart.py` for `KZ_TIMELINE`, `pace.py` for `KZ_PRESENT_LOG`), and many single-issue scripts. Line 1 of each says
  what it does: `grep -m1 "^#" tools/bench/*.py`. Also `tools\shaders`, `tools\post`, `tools\versions`,
  `tools\debug`.
- **`tools/k2xauto.py` runs the game by itself** (2026-12-23), the current version, another one with `K2X_EXE` ([START-HERE](START-HERE.md)); on the Deck `tools/k2xdeck.py` does it ([steam-deck](steam-deck.md)). How runs are compared, on the PC and on the
  Deck: [test-scenes](test-scenes.md#comparing-runs). Into the level of the save, the smoky view, turned by 180 degrees the light one, out again, in about
  two minutes; `ab` compares settings in turns, `report` prints. On this PC one run of each is enough
  to begin with (the user, 2026-12-23: "I don't think you need to do 3 runs each, I believe the repeatability is good here"); a second where it is unclear: at the smoky spot three runs lay within
  2 %, in the light view within 10 %. It works on a copy of the save. It wakes the screen first (the screen saver starts after a minute and runs on a desktop
  that input does not reach). Only while the user has said that the PC is free (AGENTS.md).
- **Ours**, in this kb: `tools/kb.py` and the hooks (HOW-DOCS-WORK.md); `tools/build.sh`, `tools/play-dev.cmd`;
  `tools/k2xlog.py` (the runtime's 600-frame GPU counters in a log, as rates per frame); `tools/k2xframes.py` (a
  `KZ_TRANSFERS` table: frame times, and the slowest frames beside the middle ones); `tools/capture/` (WPR,
  PresentMon, cdb, and `profile-session.ps1`: Nsight Systems with the runtime's timeline) and `tools/etw/` (ETW
  analysis), partly from MediEvil: [study-medievil-tools](study-medievil-tools.md). Run them from here,
  never from MediEvil's folder.

## Running the game

Two ways in (`runtime/src/main.cpp`, read 2026-12-22):

- **The launcher**: `kz2.exe` or `K2XPC.exe` started alone. It finds the disc and updates in the folder chosen, checks
  them, builds the game code from the EBOOT with the package's own recompiler and compiler, then starts the game. It
  needs the player package's layout beside the exe (`tools\ppurecomp.exe`, `sdk\`, `toolchain\`), which
  `tools/package/make_package.sh` makes in `build/package/K2XPC`; upstream's `Play Killzone 2.cmd` uses that package
  too. From a development build folder it stops: the user's first try, 2026-12-22, `build\svc\kz2.exe` alone: GAME,
  UPDATE 1.29, 1.28 DATA found, "Decrypted and matching", then "Building the game code failed. this K2XPC is
  incomplete: ...\build\svc\tools/ppurecomp.exe is missing".
- **Directly**: `kz2.exe <update>\USRDIR\EBOOT.elf [user folder]`, started in the code folder. No launcher; the game
  module is the one CMake built beside the exe, the shaders `gamedata\shaders\programs.bin`. Upstream's `run.sh` and
  `tools\bench` start it so; `kb\tools\play-dev.cmd` does it through the junction (2026-12-22: not run yet).
- **The player build**: `build\package\K2XPC\K2XPC.exe` is that launcher with everything beside it (built 2026-12-22):
  CHOOSE FOLDER (the disc folder), BUILD GAME CODE, PLAY.
- **Never press the launcher's UPDATE button in a development build**: the updater installs the release zip into the
  running exe's folder (`runtime/src/updater.cpp`).

## Game files

How the runtime finds the game (`fs_init` in `runtime/src/fs.cpp`): it is given the update's `USRDIR\EBOOT.elf`. The update
folder is what a PS3 keeps in `/dev_hdd0/game/<TITLE_ID>`: 1.28 installed, then 1.29 over it, so its `USRDIR` holds 1.29's
EBOOT and 1.28's `added_data_ps3.psarc` and `patch_data_ps3\` (else it stops: "your 1.29 folder needs update 1.28's
data"). The disc is `KZ_DISC`, or else a folder **beside the update** whose `PS3_GAME\PARAM.SFO` has the same title ID.
Map packs: `dlc_1_data_ps3.psarc` to `dlc_9`, decrypted, in the update's `USRDIR` or the disc's `PS3_GAME\USRDIR`, or
`KZ_DLC_N=file`. The package's launcher instead scans its folder "UPDATE AND GAME DATA HERE" for folders of any name
and passes the disc it found to the game as `KZ_DISC` (`runtime/src/main.cpp`), so it copes with more layouts than the
exe started directly does.

Laid out on 2026-12-22 (the user: "move things around to reflect whatever the port wants"); then the user moved the
update into the disc folder ("the files were set up wrong, but the developers instructions are needlessly confusing lol. I just had to drag
the BCUS98116 folder you made into BCUS98116-[Killzone2]"):

| Path | What |
|---|---|
| `Game Files\BCUS98116-[Killzone2]` | the disc (Trilogy, Killzone 2 v1.01): `PS3_GAME` (with the user's decrypted 1.01 `EBOOT.elf`), `PS3_EXTRA`, `PS3_UPDATE` (the console's system update) |
| `Game Files\BCUS98116-[Killzone2]\BCUS98116` | the update: 1.28's folder with 1.29's `PARAM.SFO`, `EBOOT.BIN` and decrypted `EBOOT.elf` put over it; 737 files in `patch_data_ps3` |
| `Game Files\Update packages` | the two original `.pkg` files, and the two files of 1.28 that 1.29 replaced |
| `<workspace>\BCES00081` | **junction** to that update (repointed after the move): upstream's 35 dev scripts and suites open `../BCES00081/USRDIR/EBOOT.elf` |
| `<workspace>\Killzone 2  BCES00081` (two spaces) | **junction** to the disc: the disc beside that update, and the name six scripts open directly (`run.sh`, `tests/text/run.sh`, `tools/bench/levelscript.py`, ...) |

The junctions carry upstream's European names but hold the USA copy; the runtime goes by the title ID in `PARAM.SFO`
(BCUS98116), not by folder names. Through the junctions the disc is found beside the update; through the real path
inside the disc folder it is not, so the exe started there directly needs `KZ_DISC` (checked by simulating
`fs_init`'s rules after the move, not run). Removing a junction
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
| `<workspace>\K2XPC-upstream` | a second checkout of the same repo; the packages that are played and measured: `build\package\` (play-names, test-skin, v131-official and others) |
| `<workspace>\spu-work\` | four more checkouts, for agents that wrote SPU programs anew |
| `<workspace>\Game Files` | the user's game files (16 GB): [Game files](#game-files); never in git |
| `<workspace>\BCES00081`, `<workspace>\Killzone 2  BCES00081` | junctions for upstream's scripts: [Game files](#game-files) |
| `<workspace>\captures` | captures and traces (`tools/capture`; `K2X_CAPTURES` moves them) |
| `...\K2XPC-BTD-Collaboration\build` | `svc` (development build), `package\K2XPC` (player build, 176 MB) and `package\K2XPC.previous`, `pkg` (67 MB), `toolchain` (170 MB), `downloads` (817 MB), the suites' builds |

Build output stays where upstream puts it, `build\` in the code checkout (git-ignored). Free on 2026-12-22: C: 247 GB,
D: 1.9 TB, H: 6.1 TB; move captures with `K2X_CAPTURES` if C: fills. `H:\Backups` belongs to the MediEvil backups: do
not touch it.
