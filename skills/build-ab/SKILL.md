---
name: build-ab
description: Build K2XPC and run A/B comparisons between builds or settings - a snapshot of the build before each change, swapping only the exe, the windowless tools/bench drivers (sands.py, the Corinth Sands benchmark), launch etiquette, and how to judge the result. Use for any regression check, performance comparison or "does the change still work" run.
---

# Build and A/B runs

From MediEvil's build-ab skill, rewritten for K2XPC on 2026-12-22, corrected 2027-01-02. **Which build is the current one and how it is started: kb `docs/START-HERE.md`, "Current state".**

## What runs are made with

- **This PC:** `kb/tools/k2xauto.py` (its head comment explains it), which runs the version we play; `K2X_EXE` names another package. It loads a kept save, plays the views or a route, measures, quits.
- **The Steam Deck:** `kb/tools/k2xdeck.py run NAME ... --wait 7200` with `K2X_DECK=agreed`, only for a series the user has agreed to; kb `docs/steam-deck.md`. Nothing may keep the Deck awake.
- **Saves, routes and how runs are compared** (the Deck: in turns within one run; the PC: one run per setup): kb `docs/test-scenes.md`. Read it before any run.
- Upstream's `tools/bench/sands.py` (below) is for a check without a window.

## Build (never while the game runs)

From Git Bash, in `<workspace>`:

```
sh kb/tools/build.sh                      # the development build: recompilers, shaders, CMake, kz2 + k2xpc_game in build/svc (~1 min)
sh kb/tools/build.sh build [TARGET ...]   # only Ninja: kz2 k2xpc_game, or services_tests, rsx_tests, ...
sh kb/tools/build.sh package              # the player build, build/package/K2XPC, keeping the player's saves, settings and game code
```

Two builds, each with its own settings, saves and shader cache: the development build (`build\svc\kz2.exe`, started by
`kb\tools\play-dev.cmd`, user data in the code folder's `userdata\`) and the player build (`build\package\K2XPC\K2XPC.exe`,
the launcher as players get it; its own `userdata\`, `game\`, `k2xpc.cfg`). Compare like with like: the player build is
profile-guided, the development build is not, and only a package has our switches on by itself (`runtime/src/defaults.cpp`). `run.sh` builds and then **boots the game**: not a build command.

- Source `env.sh` first: the `ninja` on the PATH belongs to another toolchain.
- Check the game is closed: `Get-Process K2XPC, kz2 -ErrorAction SilentlyContinue` (PowerShell tool).
- The game code (`generated/ppu`, `k2xpc_game.dll`) is built apart from the exe. A new hook needs the recompiler and
  three lists (`docs\BUILD.md`, "New hooks need three lists"); most runtime changes rebuild only the exe ("Only
  K2XPC.exe changed" in upstream's STATUS.md entries).

## Snapshots

- Upstream keeps a copy of the install before each change: `build/snapshots/install-before-<change>` (STATUS.md). Do
  the same before changing code for a comparison: `cp -p` the exe (and the game DLL, if it changes) into
  `build/snapshots/<branch>-<commit>/`. Copy each build you will compare again.
- Swapping builds = copying only the exe, then `cmp` against the saved copy.
- Confirm which exe ran by its size and time [how K2XPC's log names its build: not checked].
- **Ask which build is meant when it is ambiguous** (MediEvil: "the previous release" meant the A/B baseline).

## The benchmark

`py -3.14 tools/bench/sands.py NAME [ENV=VALUE ...]`: windowless and muted, from the Corinth Sands checkpoint: the
landing scene skipped, then 8 s still, 8 s of slow mouse turns, 8 s of fire, 8 s of walking; prints the frame times of
those 32 s. From the environment: `H` (height, 1440), `FPS` (limit, 240), `EXE` (default `build/svc/kz2.exe`), `SAVE`
(a save at that checkpoint, default `build/runs/usr`), `CACHE` (shader cache, `build/cache_svc`). Output in
`build/runs/NAME` (log, `frames.ft`). It opens `../BCES00081/USRDIR/EBOOT.elf`: settle this PC's layout first.
Other drivers (`section.py`, `missions.py`, `skirmish.py`, `menuload.py`, ...): line 1 of each says what it does.

## Settings for a run

- `userdata/port_settings.txt` holds the PC settings; `KZ_HEIGHT` and `KZ_FPS` override them for one run without
  changing the file (`docs\PC_SETTINGS.md`).
- Back up a settings file before editing it (`cp -p` into the scratchpad), keep its line endings, and re-read it before
  each launch: the user and the game's menus write it too.

## Launch etiquette

- **Every launch needs the user's explicit go**, windowless ones too (`sands.py` starts the game; the exception for `k2xauto.py`: AGENTS.md); one change per
  launch; no builds, exports or replays while the game runs: its frames are the measurement.
- Keep the log quiet in performance runs: no periodic diagnostics (native-diagnostics skill).

## Judging

- Report the lows (1 % / 0.1 %) and the longest frames, not only the average; a still view hides what turning shows
  (`sands.py` has both).
- How often: kb `docs/test-scenes.md`, "Comparing runs" (one rule for the PC, another for the Deck). The first run after a new shader cache is slower (upstream, 2026-12-22).
- Upstream measures on an RTX 3080 and i7-13700KF; this PC is a 7800X3D and RTX 4090: compare only runs made here.
- Status words: found / confirmed / built / run / verified (the user's word).
