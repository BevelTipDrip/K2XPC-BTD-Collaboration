---
name: hang-crash-capture
description: Capture and read where a hung or crashed K2XPC is stuck - cdb non-invasive stacks and a minidump of the live process (its PDB names the functions), K2XPC's own KZ_STACKS guest call stacks, the FATAL report of kz_fatal in last_run.log, and a debugger that breaks there (kb/tools/capture/windbg.ps1). Use whenever the game hangs (black screen, frozen picture) or crashes, before the user closes it.
---

# Hang and crash capture

From MediEvil's skill (2026-11-15), rewritten for K2XPC on 2026-12-22. **Not run on K2XPC yet.**

## A hang: capture before anyone closes it

**The user runs `kb\tools\capture\hang.ps1`** (2026-12-23, worked): it asks for administrator rights and writes stacks and a
small dump to `<captures>\hangs`. A game started from an administrator window cannot be read from here (Win32 error 5).
With KZ_WAITS on, the last events before the hang say what the main thread waited for (return address).

Ask the user to leave the game open; capturing is read-only and safe.

1. The PID: `tasklist //FI "IMAGENAME eq K2XPC.exe"` (the development build: `kz2.exe`).
2. Non-invasive attach (suspends the threads briefly, then detaches and leaves the game as it was), from PowerShell:
   ```
   $sp = '<scratchpad>'; $cdb = 'C:\Program Files (x86)\Windows Kits\10\Debuggers\x64\cdb.exe'
   & $cdb -pv -p <pid> -lines -c ".dump /o /mhtu $sp\hang.dmp; ~*k 40; qd" > "$sp\hang-stacks.txt"
   ```
   Thread names are in the `Id:` lines. K2XPC names its threads: "gpu queue" (the RSX command queue), "gpu recorder",
   "vertical blank", "window and input", "gpu pipelines", "SPURS <ea>.<n>", the game's own threads by their names
   (`runtime.cpp`, `spurs.cpp`, `gpu/vk.cpp`, `gcm.cpp`). Keep the stacks of a real finding in kb `docs/data/`.
3. Symbols: the exe is linked with `-DEBUG`, so cdb names K2XPC's own functions from its PDB, which the build leaves
   beside the exe in the build folder; the package copies only the exe [inferred: the debugger then finds the PDB
   through the path the exe records]. Use the exe that ran; if it was rebuilt since, use its snapshot. The game code
   is native, in `k2xpc_game.dll`: its functions are `sub_<address>` (`tools/bench/fnof.py ADDR` prints one).
4. Read it as a cycle: for each key thread, what it waits on and who must release it.

**K2XPC's own:** `KZ_STACKS=seconds` writes the guest call stack of every thread that long after the start, and the
command queue's put / get (`runtime.cpp`, `stacks_now`); set it for a run that hangs reproducibly.

## Crashes

- A failure goes through `kz_fatal` (`runtime.cpp`): `FATAL on thread <id> (<name>): <message>` and the guest
  registers, at the end of `last_run.log` (the Play script names it). Access violations in game code are reported as a
  guest read or write of an unmapped address, with the host code's module and offset.
- To stop there live: `tools\capture\windbg.ps1 [-Cdb]` attaches with `windbg-k2xpc.txt`: first-chance access
  violations ignored (the renderer write-protects guest pages and handles the faults itself, `gpu/watch.cpp`), a
  breakpoint on `kz_fatal`.
- A host stack overflow prints `FATAL: host stack overflow` and ends the process with code 3.
- A player's report: F9 with `KZ_BUGS` makes a picture and a two-frame recording (`docs\RENDERER.md`); a recording
  holds game data, so it stays out of git and these docs.

## Pitfalls

- Never a full-memory dump by default (gigabytes); `/mhtu` (handles, threads, unloaded modules, stacks) was enough for
  every MediEvil hang.
- A crash can hide a different hang: read each run's own log before assuming (MediEvil, 2026-11-15).
