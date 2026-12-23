---
id: gpu-half-busy-uneven-frames
kind: issue
title: "In a level: about 115 fps, 0.1 % lows 66 and highs over 150, with the GPU only about 50 % busy"
state: in progress
priority: high
opened: 2026-12-22
updated: 2026-12-22
cards:
  - "[[frame-transfers]]"
docs:
  - building-and-tools.md
  - study-medievil-performance.md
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

**MediEvil's methods** for the same symptoms (read 2026-12-22 by two agents): [study-medievil-performance](../docs/study-medievil-performance.md).
Its first candidates for K2XPC [inferred]: CPU/GPU lockstep through the occlusion spin (4.1 ms GPU + 3.2 ms `draw()` is
close to the 8.7 ms frame, as MediEvil's turn-taking cases); GPU idle at the frame boundary (whole-frame submission, the
frames-ahead bound); timed guest waits rounding up to whole milliseconds; SMT sibling and interrupt-core contention;
runtime sync overhead on the PPU main thread. Also: MediEvil found PGO and x86-64-v3 builds spikier, and the player
build is both (a same-spot A/B against the development build would show it here).

Next step, the user runs it (administrator), in PowerShell, exactly (it now also writes the transfer table):

    powershell -NoProfile -ExecutionPolicy Bypass -File "$env:USERPROFILE\Killzone II PC\kb\tools\capture\profile-session.ps1" -Tag gpu-half-busy

(`-DryRun` added at the end prints what it would start; checked 2026-12-22 for both builds). On the player build. At the spot, F7 starts an Nsight Systems capture (GPU metrics at 20 kHz: graphics and SM busy,
PCIe throughput [to confirm in the capture]; CPU context switches and samples of the game's threads) and the runtime's
own timeline of the next 300 frames (`KZ_TIMELINE`: what the main thread, the SPU jobs and the queue waited for); F7
again stops. The whole run also records every flip's time (`KZ_FRAMES`) and a clock in the log (`KZ_LOG_TIME`). Then:
frames lined up across the three, slow frames against fast ones.

**The user on the VRAM mirror** (2026-12-22): "if we are mirroring VRAM and uploading it in small packages over time, and
we are re-uploadin the same data over and over again, that is very inneficient, and is the exact kind of pipeline
draining behavior." **Read in the code** (`state.cpp`, `mirror`; `vk.cpp`), not measured: the mirror is a VRAM copy of
the RSX's local memory used for vertex data; a 4 KB page is copied again only when the game wrote it since (its watch
generation); when that page is still used by a batch the GPU has not finished, the batch gets `pre_waits`, a pipeline
barrier before its copies (all earlier vertex and transfer work must end first): a drain at batch boundaries that no
wait counter saw. Vertex data the mirror does not take (main memory, ranges that change too often) is staged and
copied again for every draw. Also read: the engine's main thread spins in `report_wait` until a pixel count arrives
from the GPU, a CPU-on-GPU wait the counters did not count either.

**Built** 2026-12-22 at the user's request ([frame-transfers](../changes/tooling/frame-transfers.md), branch
`feature/frame-transfers`): `KZ_TRANSFERS`, one row per frame of all of that (mirror pages, `pre_waits`, staged vertex
bytes, index and constant bytes the GPU reads over PCIe, pixel-count waits, textures, surfaces, read-backs, GPU time,
the queue thread's time), read with `kb/tools/k2xframes.py` (slowest frames beside the middle ones). In the player
build since 2026-12-22 21:17, off unless set; `profile-session.ps1` sets it.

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
- 2026-12-22: the user's go; the table built (card frame-transfers), the player build made with it; the user's concern
  about the mirror recorded with what the code does (re-uploads changed pages only; `pre_waits` barriers).
