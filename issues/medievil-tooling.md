---
id: medievil-tooling
kind: issue
title: "MediEvil's skills and capture tools working on K2XPC"
state: done
opened: 2026-12-22
updated: 2027-01-02
cards: []
docs:
  - study-medievil-tools.md
---
## Now (2027-01-02): done

The skills and tools came over on 2026-12-22 and have been used on K2XPC since: WPR and PresentMon ([data](../docs/data/cap-fight-2026-12-27.txt), [[even-pace]]), Nsight Graphics ([data](../docs/data/gpu-trace-2026-12-30.txt)).
Left over: point 2 below, K2XPC's frames in ETW's time. By these notes it was not built; it stands in [open-threads](../docs/open-threads.md).

## Before (2026-12-22)

The user: "take a look at the MediEvil project and the associated skills/tools that uses, we'll want to be able to
leverage them here." Inventory and what came over: [study-medievil-tools](../docs/study-medievil-tools.md).

Done 2026-12-22: the six skills rewritten for K2XPC (`skills/`); the capture scripts, the WPR profile, the ETW analysis
tools and 24 RenderDoc scripts copied into `tools/` with K2XPC's process names, keys and folders. The ETW tools **run**
on a MediEvil export; nothing has run against K2XPC, which does not build here yet ([build-setup](build-setup.md)).

Next, in order, once K2XPC runs:
1. One capture session end to end (`capture-session.ps1`, F6 and F8) on a `sands.py` run or the user's play, and
   correct the skills by what really happens.
2. **Frame alignment**: K2XPC's frames in ETW time. `KZ_FRAMES` counts QPC in ns (`gcm_time_ns`, `gcm.cpp`); find the
   ETL's start as a QPC value, then port MediEvil's `etw_frame_threads.py`, `etw_gpu_queue_frames.py` and
   `etw_gpu_paging_frames.py` to it.
3. A launch script for Nsight Systems (MediEvil's `run-game.ps1` modes) for K2XPC's exe; a trigger other than F11 for
   Nsight Graphics.

## Ruled out

- Running MediEvil's tools in place: its folder is read only (the user, 2026-12-22) and Python writes `__pycache__`
  beside an imported module.
- MediEvil's llvm-symbolizer path (`etw_common.runtime_base`, `symbolize`, `etw_threads.py`): K2XPC's exe has a PDB.

## Evidence

- 2026-12-22, run: the 9 ETW tools on `D:\MediEvil-archive\research-data\wpr\exports\gp-10.csv` (read only;
  `K2X_ETW_PROCESS=medievil-runtime.exe`): every one finishes with output; with the default process names
  `detect_pid` stops with "no samples of K2XPC.exe, kz2.exe" as intended.
- 2026-12-22: the 7 PowerShell scripts parse without errors; `wpr-jitter.wprp` is valid XML; the Python tools compile
  with warnings as errors.

## Timeline

- 2026-12-22: opened; study written; skills and tools copied and adapted.
- 2027-01-02: closed, in a review of all notes.
