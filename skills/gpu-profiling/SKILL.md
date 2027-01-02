---
name: gpu-profiling
description: Find which GPU work is slow, or grows in the slow frames, in K2XPC on Windows - K2XPC's KZ_GPU_PROFILE and KZ_TIMELINE, Vulkan validation, Nsight Systems and Nsight Graphics, WPR JitterGpu with etw_gpu_packets, PresentMon's GPU columns. Use for any GPU-side question (GPU-bound lows, per-pass cost, GPU idle gaps, upscaler or frame-generation cost) before reaching for a toggle bisect.
---

# GPU profiling

Goal: for the slow frames, whether the GPU did more work (and which), waited for us, or waited on something else.
From MediEvil's skill (runs of 2026-12-05 to 12-12), rewritten for K2XPC on 2026-12-22. Run on K2XPC since: Nsight
Systems on 2026-12-22, Nsight Graphics' GPU Trace on 2026-12-30 (kb `docs/data/gpu-trace-2026-12-30.txt`), WPR on 2026-12-27. For what the CPU threads did in a slow frame: the frame-jitter-capture skill.

## Which tool for which question

| Question | Tool |
|---|---|
| Which frames are slow | `KZ_FRAMES` (`sands.py` prints them), PresentMon (`capture-session.ps1`, F6) |
| What crossed PCIe and what waited, frame by frame | `KZ_TRANSFERS=file` (card frame-transfers) + `kb/tools/k2xframes.py` |
| What the queue waited for, GPU batches per frame | `KZ_TIMELINE=flip` with `KZ_TIMELINE_FRAMES=n`; `tools/bench/tl.py`, `chart.py` |
| Where the queue thread spends its time | `KZ_GPU_PROFILE=seconds`: samples the queue thread for ten seconds (`docs\RENDERER.md`; `rsx_main.cpp`) |
| GPU busy, SM and memory use, idle gaps at the real frame rate | Nsight Systems, GPU metrics only (below) |
| GPU time per pass, drains, occupancy | Nsight Graphics GPU Trace (below) |
| Paging or another process on the GPU | WPR JitterGpu (`capture-session.ps1 -Gpu`) + `tools/etw/etw_gpu_packets.py` |
| GPU active per present | PresentMon's `msGPUActive`, `msUntilRenderComplete` |
| Is the synchronisation right | `KZ_VALIDATE=1` (Vulkan validation with synchronisation checks): slow, never for timing |

## Rules

- Every launch needs the user's go. Nsight and WPR need an administrator shell: the user runs them. No builds or
  exports while the game runs.
- Every tool changes what it measures (a sampler thread, an API trace, locked clocks): name it with the result and
  compare against a run without it.
- Diagnostics keep per-frame data in memory and write it at exit; periodic prints make slow frames of their own
  (MediEvil, 2026-12-12). Read a `KZ_*` switch's code for periodic output before trusting a pacing result made with it.
- The user's GPU is an RTX 4090 (Ada), as in MediEvil, so MediEvil's Nsight settings for Ada apply.

## Nsight Systems 2026.5.1 (MediEvil's working settings, `run-game.ps1`, 2026-12-05)

`nsys.exe` is `C:\Program Files\NVIDIA Corporation\Nsight Systems 2026.5.1\target-windows-x64\nsys.exe`. MediEvil
launched the game in a session that records nothing (`nsys launch --session-new=<name> --trace=none <program>`), then
`nsys start --session=<name> --gpu-metrics-devices=all --gpu-metrics-set=ad10x --gpu-metrics-frequency=20000
--gpuctxsw=true --cpuctxsw=process-tree --sample=none --reflex-events=true --stop-on-exit=false --output <file>` from a
hotkey, and `nsys stop --session=<name>`.

- GPU metrics only (`--trace=none`) runs near the real frame rate; `--trace=vulkan --vulkan-gpu-workload=individual`
  adds the API trace but halved MediEvil's frame rate: its frame times say nothing about lows.
- Never the WDDM trace: with it `nsys stop` never finished saving (2026.5.1, elevated; 2026-10-27).
- K2XPC's script (written 2026-12-22; dry run checked, not run): in PowerShell,
  `powershell -NoProfile -ExecutionPolicy Bypass -File "$env:USERPROFILE\Killzone II PC\kb\tools\capture\profile-session.ps1" -Tag gpu-half-busy`
  (add `-Dev` for the development build, `-VulkanTrace`, `-NoSampling`, `-NoNsys`, `-DryRun` to print and start nothing). It starts the player or development build in such a session with CPU sampling and context
  switches; F7 starts a capture and the runtime's `KZ_TIMELINE`, F7 again stops; `KZ_FRAMES` and `KZ_LOG_TIME` all run.
- First look, no run needed: the runtime's own 600-frame counters in the log (GPU ms per frame, waits, copies to the
  guest, uploads, stalls), as rates per frame: `py -3.14 kb/tools/k2xlog.py <log> [--min-draws N]`.

## Nsight Graphics 2026.3.1 GPU Trace (MediEvil's defaults)

**How it was done here (2026-12-30):** `K2X_NGFX="--start-after-ms 100000 --limit-to-frames 5 ..."` before `kb/tools/k2xauto.py` (no key needed), `KZ_LABELS=1` for names of passes (branch test/pass-names), then
`kb/tools/k2xgputrace.py FOLDER` on the exported tables. The card's counters have to be open to all users (NVIDIA Control Panel, Developer; the user has set it).

`ngfx.exe` options MediEvil used: `--start-after-hotkey --limit-to-frames 5 --max-duration-ms 2000 --architecture Ada
--metric-set-id 2 --real-time-shader-profiler --auto-export --keep-going`, F11 in the game to trace. **F11 is
K2XPC's window / fullscreen key**: choose another trigger before using it here. Clocks are locked during a trace, so
its times are longer than in play. Exports can be huge (MediEvil: a 17 GB sqlite): beside the captures, deleted after.
Debug labels on K2XPC's own passes make the trace readable: `KZ_LABELS=1`, on branch test/pass-names only.

## WPR JitterGpu (any build)

`capture-session.ps1 -Gpu`: Jitter plus the graphics kernel (DxgKrnl: presents, GPU queue packets, video-memory
work), disk I/O and hard faults. `etw_gpu_packets.py <export.csv> <from_s> <to_s>`: contexts by owner and the hardware
queues. With hardware-accelerated GPU scheduling the game's own queues have no DmaPacket start / stop, so their
"running" is 0; use the queued counts. Per-frame GPU queue tables (MediEvil's `etw_gpu_queue_frames.py`) wait for
the frame alignment (frame-jitter-capture skill).
