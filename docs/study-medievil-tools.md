# Study: MediEvil's skills and tools, and what K2XPC can use (2026-12-22)

The user, 2026-12-22: "take a look at the MediEvil project and the associated skills/tools that uses, we'll want to be
able to leverage them here. Don't modify those projects, they should be treated as read only." Work item:
[medievil-tooling](../issues/medievil-tooling.md).

**Looked at:** MediEvil's six skills (`%USERPROFILE%\MediEvil\medievil_2019_pc_port\.claude\skills\`), its research tools
(`research\tools\`, 82 files; one line each in `%USERPROFILE%\MediEvil\kb\docs\tools-catalog.md`), its knowledge base's
tools (`kb\tools\`; this kb's `kb.py` is their successor) and its memory (rules learned there).

**Rule:** what is used here is copied here, with a line saying where it came from. Nothing is run in MediEvil's folder
(Python leaves `__pycache__` beside a script it imports). MediEvil's own data may be read, not written.

## The two projects side by side

| | MediEvil | K2XPC |
|---|---|---|
| Approach | PS4 game on shadPS4's Vulkan renderer, guest code run from guest memory | PS3 game recompiled ahead of time: PPU and SPU code native (`k2xpc_game.dll`), own Vulkan renderer |
| Exe, symbols | `medievil-runtime.exe`, clang with DWARF: llvm-symbolizer and a guessed load address | `K2XPC.exe` (package) or `kz2.exe` (development), linked with `-DEBUG`: a PDB, so xperf and cdb name functions themselves [inferred: not run] |
| Frame timing | flip trace (`GOW3_FLIP_TRACE`): stages per flip, a `wall` row for ETW alignment | `KZ_FRAMES=file`: every flip's time in ns of QPC, 8 bytes each (`gpu/state.cpp:755`, `gcm.cpp:169`); `KZ_PRESENT_LOG=1`: QPC of each refresh, flip and present in the log; `KZ_TIMELINE=flip`: queue waits, GPU batches, SPU jobs for a few frames |
| Per-frame counters | `GOW3_FRAME_ROWS` | `KZ_TIMELINE`, `KZ_JOBSTATS=1` (time per job module and frame) |
| CPU sampling | WPR (ETW) | its own sampler `KZ_SAMPLE=FROM,SECONDS[,FILE]` (`runtime/src/sampler.cpp`) with `tools/bench/prof.py`, `lines.py`, `hotasm.py`, `mix.py` |
| GPU timing | `GOW3_GPU_PROFILE`, Nsight, WPR JitterGpu | `KZ_GPU_PROFILE=seconds` (samples the queue thread), `KZ_TIMELINE`'s GPU batches |
| Test drives | `run-game.ps1` around run.py; the user plays | windowless drivers in `tools/bench`: `sands.py` (Corinth Sands, 32 s, prints frame times), `section.py`, `missions.py`, `skirmish.py`, ... |
| Frame recordings | RenderDoc `.rdc` | `KZ_CAPTURE=file` and F9 with `KZ_BUGS=dir` (`.kzc`: commands and the memory they read), replayed by `rsxreplay`, read with `tools/rsxdump.py`, `rsxdraws.py`, `rsxstep.py` (RENDERER.md) |
| Hangs | cdb stacks of the live process | `KZ_STACKS=seconds`: the guest call stack of every thread after that time (`runtime/src/runtime.cpp`); a failure prints `FATAL ...` through `kz_fatal` |

The method of MediEvil's skills carries over; most of its tools read MediEvil's own traces and do not.

## Skills: all six carried over, rewritten for K2XPC

| MediEvil skill | Here | Carried over | Changed or missing |
|---|---|---|---|
| build-ab | [build-ab](../skills/build-ab/SKILL.md) | launch etiquette, baselines kept per build, one change per launch, judging by lows | K2XPC's build, snapshots and `sands.py`; nothing built here yet |
| frame-jitter-capture | [frame-jitter-capture](../skills/frame-jitter-capture/SKILL.md) | the light WPR profile and why, the profiler-free stretch first, never overwrite a capture, hotkeys | frame alignment through `KZ_FRAMES` (QPC) instead of the flip trace's `wall` row: not built |
| gpu-profiling | [gpu-profiling](../skills/gpu-profiling/SKILL.md) | which tool for which question, every tool changes what it measures, WPR JitterGpu | K2XPC's `KZ_GPU_PROFILE` and `KZ_TIMELINE`; the per-frame GPU queue tools need the alignment above |
| hang-crash-capture | [hang-crash-capture](../skills/hang-crash-capture/SKILL.md) | cdb non-invasive attach and minidump, read the stacks as a cycle | the PDB instead of llvm-symbolizer; `KZ_STACKS`; `kz_fatal` |
| native-diagnostics | [native-diagnostics](../skills/native-diagnostics/SKILL.md) | find a switch in code and docs, do not remember; no periodic logging in performance runs; a switch that is off costs nothing | K2XPC's `KZ_*` switches (176 `KZ_` names in `runtime\` and `tools\` on 2026-12-22, a few of them CMake options) |
| renderdoc-replay | [renderdoc-replay](../skills/renderdoc-replay/SKILL.md) | how to run the scripts, the game must not run during a replay, channel order is checked, never assumed | K2XPC's own recordings come first for the game's draws; RenderDoc for our own Vulkan work |

## Tools carried over (copied 2026-12-22)

| Here | From MediEvil's `research\tools\` | State |
|---|---|---|
| `tools/capture/`: `wpr-jitter.wprp`, `wpr-common.ps1`, `wpr-hotkey.ps1`, `wpr-session.ps1`, `wpr-capture.ps1`, `capture-session.ps1`, `presentmon-capture.ps1`, `windbg.ps1`, `windbg-k2xpc.txt` | the same names (`windbg-medievil.txt`) | process names K2XPC / kz2; captures under `K2X_CAPTURES` or `<workspace>\captures`; F8 / F6 (K2XPC uses F9 and F11); the debugger breaks on `kz_fatal`. All parse (PowerShell parser, XML); none run here |
| `tools/etw/`: `etw_common`, `etw_export`, `etw_gaps`, `etw_waits`, `etw_long_waits`, `etw_locks`, `etw_procs`, `etw_sysfn`, `etw_stacks`, `etw_timeline`, `etw_gpu_packets` | the same | `etw_common` keeps only what is not MediEvil's (process from `K2X_ETW_PROCESS`); `etw_long_waits` names a waker's role from xperf's frame names. **Run 2026-12-22** on a MediEvil export (`D:\MediEvil-archive\research-data\wpr\exports\gp-10.csv`, read only, process set to MediEvil's): 9 of 9 finish with output. Not run on a K2XPC capture |
| `tools/renderdoc/`: 24 scripts (`draw_io`, `draw_state`, `pixel_history`, `pass_images`, `shader_draws`, `save_target`, `save_texture`, `resource_usage`, `debug_pixel_values`, ...) | `research\tools\renderdoc\` | unchanged; they use RenderDoc's API only. Compile; not run on a K2XPC capture. `draw_io`'s `RD_SPV_DIR` expects shadPS4's cache names, K2XPC's `KZ_SPV_DUMP` writes `HASH.vert.spv` / `HASH.frag.spv` |

## Not carried over, and why

| MediEvil tools | Why not |
|---|---|
| `flip_*.py`, `camera_cadence.py`, `view_track.py`, `lock_phase.py`, `wait_frames.py`, `frame_rows.py`, `series.py`, `sections_*.py`, `texcache_series.py`, `physx_queries.py`, `dan_trace.py`, `mutex_holders.py`, `toggle_ab_sections.py` | they read MediEvil's own traces and logs (flip trace, `GOW3_*` switches); K2XPC's equivalents are upstream's `tools/bench` readers |
| `etw_frame_threads.py`, `etw_gpu_queue_frames.py`, `etw_gpu_paging_frames.py` | per frame through the flip trace's `wall` row; worth porting once K2XPC frames line up with ETW time (next step of [medievil-tooling](../issues/medievil-tooling.md)) |
| `etw_threads.py`, `etw_thread_profile.py`, `etw_common`'s `runtime_base` and `symbolize` | built around llvm-symbolizer for a DWARF exe and MediEvil's guest / runtime split; with a PDB xperf names the frames |
| `run-game.ps1`, `tee_run.py`, `toggle-ab.ps1`, `toggle-groups.ps1`, `launcher.cmd`, `build-*.sh`, `pgo-merge.sh` | MediEvil's run.py, launcher, toggles and MSYS2 build; K2XPC runs through its own exe, `tools/bench` and `tools/pgo` |
| `nsys-bisect.ps1`, `ngfx-test.ps1`, Nsight modes of `run-game.ps1` | the Nsight command lines are worth taking (gpu-profiling skill); the scripts test MediEvil's launch path |
| `deck*.sh`, `apu_trace.py`, `frame_clocks.py`, `state_power.py`, `deck_summary.py` | the Steam Deck; K2XPC is Windows only today |
| `uasset_props.py`, `ue4_kismet/`, `ghidra/`, `eboot_xref.py`, `models/`, `meter/`, `membench/`, `ngx_probe/` | UE4, MediEvil's eboot, its VRR model, colour meter, memory test. `ngx_probe` (which Vulkan extensions DLSS needs) may help [upscaling](../issues/upscaling.md) later |
| RenderDoc: `view_ub`, `lut_probe`, `cube_array_*`, `shadow_usage`, `covering_buffers`, `resource_names`, `spv_cache_scan` | UE4 buffers, MediEvil's guest addresses, shadPS4's cache |
| MediEvil kb's `patchmap.py`, `issue2card.py` | `kb.py` replaces `patchmap.py`; `issue2card.py` reads MediEvil's launcher's bug reports |

## Rules from MediEvil that hold here

From its skills and memory, with their dates there; each is in the skill that needs it.

- Every launch needs the user's go; one change per launch; no builds, exports or replays while the user plays or
  measures (2026-10-30, 2026-11-15).
- A run with periodic log lines is not a run to judge performance by; diagnostics keep rows in memory and write them
  at exit (2026-11-15, 2026-12-12).
- Never the built-in WPR `CPU` profile for jitter: it cost 10.5 % of MediEvil's CPU and made the jitter it measured
  (2026-11-15). A profiler-free stretch first, in the same session.
- Every capture gets a new name; nothing is overwritten (2026-11-25).
- Judge by lows and worst frames, and in motion, not by averages of a still view (2026-11-15).
- After one or two inconclusive A/Bs, trace the bad data to its source instead of toggling (2026-11-07).
- Keep measured and inferred apart; check an inference against what the user saw before building on it (2026-12-13).
