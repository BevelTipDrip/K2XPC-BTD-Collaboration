# Our build on the Steam Deck

How a build of ours gets to the Deck (first done 2026-12-28, the user: "can you push the game files, and the newest build of this to my steamdeck over SSH?"). What the Linux version is and how players start it: upstream's
`docs/STEAMDECK.md` in the code. The Deck is `ssh deck` (key login, set up for MediEvil; the address is in the PC's ssh configuration and does not belong here).

## What is where on the Deck

| | |
|---|---|
| `~/Applications/K2XPC-BTD-x86_64.AppImage` | our build |
| `~/K2XPC-BTD` | all it writes: game code, saves, settings, log (`userdata/k2xpc.log`), `k2xpc.cfg`. An official K2XPC would use `~/K2XPC`: the two never meet |
| `~/K2XPC-BTD/switches.txt` | our switches, one a line. An empty file: as upstream made it. Deleted: written anew |
| `~/Games/Killzone2` | the game folder, without PS3_UPDATE (18.7 GB; `scan_folder` in k2xpc.cfg points there) |

## A new build

1. `git archive -o work-src.tar <branch>` in the code. The branch needs `feature/linux-build` (below).
2. In Debian under WSL, once: `tools/linux/deck/prepare.sh <folder with the three downloads>`; then for each build `tools/linux/deck/build.sh <work-src.tar> <util_shaders.inc of the Windows build> <Vulkan SDK>`: three minutes.
3. `scp` the AppImage to `~/Applications`, and compare the sums.
4. The game code, if `tools/` or `sdk` in the package has changed: BUILD GAME CODE on the setup screen, or over SSH `K2XPC-BTD-x86_64.AppImage --build-game <EBOOT.elf>` with `KZ_DISC=<the disc's folder>`, in a unit of its own
   (`systemd-run --user --unit=k2xpc-build`), so that it goes on when the connection ends.
5. The game files, once: `tar -cf - --exclude=... <folder> | ssh deck 'tar -xf - -C ~/Games/Killzone2'`: under two minutes over Wi-Fi 6.

**A start of the game there needs the user's go like any other.** Clang and Python for the Deck, SDL and the film decoder come from upstream's own AppImage; only the program, `sdk`, `tools` and `AppRun` are ours.

## What had to be corrected (`feature/linux-build`, 2026-12-28)

- **Two hooked functions stood in `k2xpc_game.def` as well (`sub_000622C0`, `sub_004E0750`): twice in the program, it does not link.** On Windows the program's own win. `linux/game/exports.py` leaves them out now; the list itself stays, as the
  launcher's stamp counts it and a change makes every player build again. **Pull request 133 has the second one: it does not link with upstream's Linux scripts.** Our check on Linux (`tools/linux`) had linked without the trampolines.
- In `work` only, not in the pull request: `pipe` is a function of the C library; Windows' jump buffer, `QueryThreadCycleTime`, `Beep`, the F8 key, the unhandled-exception filter; `mem_mapped` and `section_alone` in the part for Linux.

## Not tried yet

Everything about speed there. The first set of switches is what we play with on the PC, without `KZ_FRAMES_AHEAD=2` and `KZ_PRESENT_THREAD` (each up to 16 ms of delay at 60 fps) and without `KZ_VERTEX_VRAM` (only tried with NVIDIA).
