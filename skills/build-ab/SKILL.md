---
name: build-ab
description: Build K2XPC and run A/B comparisons between builds or settings - a snapshot of the build before each change, swapping only the exe, the windowless tools/bench drivers (sands.py, the Corinth Sands benchmark), launch etiquette, and how to judge the result. Use for any regression check, performance comparison or "does the change still work" run.
---

# Build and A/B runs

From MediEvil's build-ab skill, rewritten for K2XPC on 2026-12-22. **Nothing has been built or run on this PC yet**
(kb work item `build-setup`); the commands are upstream's as read that day (`docs\BUILD.md`,
`tools\package\make_package.sh`, `tools\bench\sands.py` in the code). Correct this page after the first real run.

## Build (never while the game runs)

From Git Bash, in `<workspace>\K2XPC-BTD-Collaboration`:

```
. ./env.sh && ninja -C build/rel kz2      # the development exe, build/rel/kz2.exe (run.sh does this, then boots)
tools/package/make_package.sh             # the package as players get it, in build/package/K2XPC
```

- Source `env.sh` first: the `ninja` on the PATH belongs to another toolchain.
- Check the game is closed: `Get-Process K2XPC, kz2 -ErrorAction SilentlyContinue` (PowerShell tool).
- The game code (`generated/ppu`, `k2xpc_game.dll`) is built apart from the exe. A new hook needs the recompiler and
  three lists (`docs\BUILD.md`, "New hooks need three lists"); most runtime changes rebuild only the exe ("Only
  K2XPC.exe changed" in upstream's STATUS.md entries).
- The package exe is profile-guided (`-DKZ_PGO_RT=use`, `tools/pgo/runtime.profdata`); compare like with like.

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

- **Every launch needs the user's explicit go**, windowless ones too (`sands.py` starts the game); one change per
  launch; no builds, exports or replays while the game runs: its frames are the measurement.
- Keep the log quiet in performance runs: no periodic diagnostics (native-diagnostics skill).

## Judging

- Report the lows (1 % / 0.1 %) and the longest frames, not only the average; a still view hides what turning shows
  (`sands.py` has both).
- Run each side at least twice; the first run after a new shader cache is slower (upstream, 2026-12-22).
- Upstream measures on an RTX 3080 and i7-13700KF; this PC is a 7800X3D and RTX 4090: compare only runs made here.
- Status words: found / confirmed / built / run / verified (the user's word).
