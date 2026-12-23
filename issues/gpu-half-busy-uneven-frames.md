---
id: gpu-half-busy-uneven-frames
kind: issue
title: "In a level: about 115 fps, 0.1 % lows 66 and highs over 150, with the GPU only about 50 % busy"
state: in progress
priority: high
opened: 2026-12-22
updated: 2026-12-22
cards: []
docs:
  - building-and-tools.md
issues:
  - "[[performance-fixes]]"
---
## Now (2026-12-22)

**Seen by the user** (2026-12-22, the player build of 1.0.7, 3840x2160, no frame limit, MSAA 0, post effects 1080,
borderless, RTX 4090): "Once loaded into a level, the frame rate average is around 115, but it's swinging wildly between
66 FPS .1% lows, and 150+ highs. And you know what? GPU usage is only 50%." Shown by the NVIDIA overlay; "The wattage
the card is pulling also reflects the usage."

**The user's view** (2026-12-22): "Yes, the GPU is being starved, but the highest probability is either the CPU cannot
feed or fast enough, or the bandwidth limitations of the PCI-E bus are adding time to each frame. So, we want to profile
the CPU, GPU, and monitor all of the VRAM <-> system transfers the game is doing, and across multiple frames."
(First hypothesis, earlier the same day: synchronous transfers, readbacks, pipeline drains.)

**Measured** in that run's log (the runtime's own counters, every 600 frames; `kb/tools/k2xlog.py`; 200 periods in the
level, about 120,000 frames; [gpu-periods-2026-12-22.txt](../docs/data/gpu-periods-2026-12-22.txt)), per frame, median
(95th percentile): GPU's own time **4.14 ms** (4.76); queue thread in `draw()` 3.17 ms (3.62) for 2,033 draws; waits for
the GPU **0.00** (0.00, at most 0.09); copies to the guest (readbacks) **0.00** (at most 0.06); texture uploads 426
(540), but 0.11 MB (0.14); surface loads and write faults under 1; pipeline-creation stalls 0.

**Inferred, not checked**: at about 115 fps (8.7 ms) the GPU works about half of each frame, as the overlay says. The
queue never ran the two frames ahead of the GPU it may (a wait would be counted), so the GPU waits for the CPU side,
not the other way round. Readbacks and the GPU waits the runtime counts are not the cause. Not yet measured: the PCIe
traffic these counters do not see: index and constant data the GPU reads from host memory (the `ring`, `vk.cpp`) and
the vertex data staged in host memory and copied to VRAM (`vstage` to `vmem`); and which CPU thread sets the pace
(the game's main thread, the SPU job workers, the queue thread's work outside `draw()`). These are 600-frame averages:
the swings between frames are not in them.

Next step, the user runs it (administrator), in PowerShell, exactly:

    powershell -NoProfile -ExecutionPolicy Bypass -File "$env:USERPROFILE\Killzone II PC\kb\tools\capture\profile-session.ps1" -Tag gpu-half-busy

(`-DryRun` added at the end prints what it would start; checked 2026-12-22 for both builds). On the player build. At the spot, F7 starts an Nsight Systems capture (GPU metrics at 20 kHz: graphics and SM busy,
PCIe throughput [to confirm in the capture]; CPU context switches and samples of the game's threads) and the runtime's
own timeline of the next 300 frames (`KZ_TIMELINE`: what the main thread, the SPU jobs and the queue waited for); F7
again stops. The whole run also records every flip's time (`KZ_FRAMES`) and a clock in the log (`KZ_LOG_TIME`). Then:
frames lined up across the three, slow frames against fast ones.

**Proposed, not started** (a code change, needs the user's go and a card): a per-frame table of every transfer, kept in
memory and written at exit (as MediEvil's frame rows): bytes and count per kind (texture uploads, vertex staging copies,
`ring` bytes the GPU reads over PCIe, page uploads after write faults, surface loads, copies to the guest), waits and
their time, the queue thread's busy time, the frame's GPU time. Off by default and free when off; a candidate for
upstream.

## Ruled out

- 2026-12-22, for the averages: readbacks and the GPU waits the runtime counts (0.00 a frame in the level), pipeline
  creation (0 stalls). Not ruled out for single frames: the counters are 600-frame totals.

## Evidence

- 2026-12-22: the user's numbers, quoted above.
- 2026-12-22, read in the code: the counters and the 600-frame log line (`state.cpp`, the `gpu: flip` line), `KZ_SLOW`
  (same file), the exit report `backend_report`.

## Timeline

- 2026-12-22: opened from the user's first in-level run.
- 2026-12-22: that run's counters read (no waits, no readbacks, GPU about 4.1 ms a frame); `profile-session.ps1`
  written (not run); a per-frame transfer table proposed.
