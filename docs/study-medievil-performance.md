# Study: MediEvil's performance methods, and what K2XPC can take (2026-12-22)

The user, 2026-12-22: "You should use a sub agent or two to read the MediEvil documentation, and report on all of the
different methods used to improve performance there... it dealth with a lot of the same issues." Two agents read
MediEvil's knowledge base (read only: `%USERPROFILE%\MediEvil\kb\docs\fix-inventory\`, the cards in
`%USERPROFILE%\MediEvil\kb\patches\<area>\`, LANDMINES.md, the plans and studies they cite). This page is their two
reports, lightly edited. **Every MediEvil number is MediEvil's** (the same PC: RTX 4090, 7800X3D, mostly 4K native),
with MediEvil's status words; **every "K2XPC" line is an inference** of the agent's, to be checked here before use.
Cards are `%USERPROFILE%\MediEvil\kb\patches\<area>\<id>.md`, docs `%USERPROFILE%\MediEvil\kb\docs\...`.

MediEvil's pipeline, for reading it: stage A decodes the command stream, stage B records draws (its limit in heavy views,
~1.6-2.1 us a draw), a Vulkan recorder thread replays them; guest memory is copied into a VRAM "arena". K2XPC's
counterpart is one queue thread that translates and records (~1.6 us a draw, 2026-12-22 counters).

**The user on parts 1 and 2** (2026-12-22): "It seems like the agents missed out on the really important fixes, and just
looked at very surface level aspects. The MediEvil port completely re-designed the way memory is handled." **Part 3**
is that memory work, read from MediEvil's own pages in this session (not by an agent; the pages read are listed
there), with K2XPC's counterpart read in its
code and the first per-frame run of 2026-12-22. The inferences of parts 1 and 2 that rested on averages are marked
withdrawn where they stand.

## Part 1: GPU side, transfers and occlusion

### Three lessons that changed how MediEvil judged everything

- **GPU utilisation % misleads**; use GPU active time per frame (`study-frame-cost-2026-10-29.md`): a "10 ms" fight
  frame was 6.3 ms of work plus 3.7 ms idle; in an Nsight Systems capture 607 of 646 ms of GPU idle was "stage B had not
  submitted yet", only 38 ms idle with work queued. A "9 % GPU gain" from narrow barrier stages was overturned to -0.8 %
  (N-16): idle variance.
- **Diagnostics change timing**: spikes vanished with logging on (N-8, N-23); the flip trace cost the cap (~228 with
  spikes against a steady 237, LANDMINES 8b). Judge lows only from runs without per-frame logging.
- **R4a's symptom is K2XPC's**: the user then, "GPU at ~50% in the busy area, the frame rate rapidly jumping between
  75 FPS and" more; the cause was a wait on query results and a sync stall, not GPU throughput (`ue4\R4a.md`).

### Occlusion: from "everything visible" to HZB with results 3-4 frames old

- **Step 0, inherited "visible"** (`ue4\occlusion-queries-off.md`, active as fallback): shadPS4 wrote every counter at
  decode, valid, ever-growing: every query read visible. ~130-160 queries a frame in the heavy view; their box draws
  cost ~150 draws a frame and culled nothing. UE4's render thread spun ~1.3 M times a second in
  `RHIGetRenderQueryResult` until stage A had decoded the frame: ~28 % of the busiest game thread.
- **R4a, queries 2 frames old** (`r.NumBufferedOcclusionQueries=2`, **rejected**): the spin fell 1.3 M -> 100 k a
  second, but the heavy view got slower: median/min 94.3/80.7 -> 75.3/74.6 fps, p99 14.6 -> 16.2 ms, CPU blocked on GPU
  1.3 -> 21.9 %. Inferred there: removing one wait exposed a harder sync point. Do not retry without a new reason.
- **T-O1, queries off** (run): ~150 fewer draws, 132-135 vs 127-130 fps (+5 %); the user saw no issues.
- **O2/O3, real Vulkan occlusion queries** (`stage-b\O2-O3.md`, superseded): query segments per render pass, a
  completion thread reads results and writes totals into guest memory (2^32 when no slot: never wrongly hidden).
  T-O2b (buffered 1): 39-63 % hidden, results 7-9 ms late, 86-89 fps, stage B only 40-46 % busy, stage A idle 53 %: the
  render thread waits for last frame's results and the pipeline starves. T-O2c (2): 168-192 fps, 1 % lows 15-20 % worse.
  T-O2d (3): 188-203 fps, 1 % lows 75 to 135, "lots of large spikes". O3, submit at every query pass end: ~128 submits a
  frame, 126-129 fps, "as bad as they've ever been". T-O3b, rate-limited (submit only when the oldest event is >= 1 ms
  old): ~1 submit a frame, 181-185 fps. T-O3c (2 + rate limit): still camera 205-221, lows "tank" when panning (a 58.4 ms
  frame beside a 59.2 ms result outlier). Latency split (T-O2d): decode -> submitted 2.6-3.0 ms, submitted -> GPU done
  4.8 ms, done -> written 0.00 ms. Dropped: correct, but the game's wait cost more than culling saved.
- **UE4's HZB occlusion** (a 256x256 results texture read back): T-HZ1, stale readback: 169-171 fps but "Dan himself
  gets culled, sometimes the ground or enemies" (each frame gives every primitive a new index: another frame's texture
  under this frame's indices is random culling). T-HZ2b, precise: correct, ~2.6 ms wait a frame, 110-116 fps. T-HZ3,
  precise + `R1-readback` (submit right after the copy): ~1.7 ms wait, ~125 fps; the floor, since the game reads frame N's
  results at the start of N+1.
- **`ue4\hzb-remap.md`** (active, default; design `study-hzb-double-buffer.md`): a host hook replaces the game's
  `FHZBOcclusionTester::MapResults`, serves the newest *finished* readback without waiting, and remaps it by object key
  (PrimitiveId, CustomIndex) from the producing frame's indices to the current ones; unknown keys read visible (the
  game's own rule), any failure serves all visible; keys, not bounds (box centres move with the camera). T-HZ4: no
  pop-in, 160-178 fps, p99 6.7-7.3 ms (queries off ~130); T-HZ4d/e: median 187 fps; later results 3-4 frames old.
  Pitfalls: hooks and cvars decided together; needs deferred readbacks (LANDMINES 20); any extra download of the range
  forces a resync.
- **Follow-ups**: `caches\micro-mip-targets.md` (N-22: HZB mips 5-10 never rendered, so large boxes read visible;
  fixed: 30-67 % hidden, overlay avg/1 %/0.1 % 217.7/184.5/164.9 vs 207.6/170.6/94.3; lenient culling looked like a remap
  bug but was the pyramid). `caches\park-unmapped.md` (N-23/24: after real culling, view switches spiked 8-9.5 ms while
  render targets were freed and re-created 12-38 times a second; parked: "big spikes gone", best heavy-area 0.1 % lows).
  HZB host shadow (256 KB results to host memory, no page watch; "in combat basically no stutters"; trade-off: a fast turn
  to a new heavy view serves new keys visible).
- **K2XPC [inferred]**: `report_wait` is O2b's situation (an in-frame wait for GPU pixel counts; MediEvil measured stage
  B 40-46 % busy there). MediEvil never wrote its own HZB (it used UE4's and fixed the host side): ours would be new work.
  What transfers: serve older results only keyed by object identity, never by slot (T-HZ1); check that Killzone 2's
  report slot to object mapping is stable across frames; fall back to "visible" when missing or too old; if the game must
  wait, submit early but rate-limited (O3b).

### GPU synchronisation and barriers

- **Lean barriers** (`stage-b\lean-barriers.md`, verified by the user): Nsight Graphics showed the front end waiting for
  idle 44-66 % of each fight frame (312-487 drains; 174 barriers and 310 pass ends a frame, nearly all ALL_COMMANDS). A
  read after a read in the same layout records no barrier; depth sampled while bound read-only stays read-only; stencil
  re-binds record none. Pass-breaking barriers 89-131k -> 48-70k per 5 s; fight at a 120 cap, 1 %/0.1 % lows 107.6/100.5
  -> 119.7/117.4 (against an earlier run); the user: GPU usage steady instead of swinging 60-100 %.
- **Narrow image stages** (N-4, kept): -0.8 % GPU active, drain count unchanged (204-214): the driver drains at layout
  changes and pass breaks whatever the masks say. **Remove barriers and pass breaks; narrowing them does not help.**
- **Deferred labels** (recorder fences, E1, W2, B1): labels the game sees are written by the recorder after the copies
  queued before them, so stage B never waits; W2 makes the end-of-pipe readback wait cover only copies that read those
  ranges (64 KiB granules). The full wait was 21 % of stage B (T-P3); E1+W2 0.52 -> 0.23 us per packet; Deck 70.2 ->
  74.2 fps. A label must never overtake earlier copies (guest heap corruption, 2026-10-01). **K2XPC**: applies if RSX
  semaphores or labels are written after a host wait.
- **GPU-ordered fences** (`stage-b\U5-2.md` rejected, `gate2-ordered-fences` reverted): -36 % on the Deck (64.0 -> 41.2):
  UE4 waits each frame on the newest frame's label, so CPU and GPU take turns (frame = CPU + GPU, not the larger).
  **K2XPC [inferred]**: 8.7 ms ~ 4.1 GPU + 3.2 queue thread + the rest looks like such a relay (**withdrawn 2026-12-22**: a sum of averages, which says nothing about frames that swing between 6 and 18 ms (the user: "the average, especially in these early stages, is deceptive. We want to look at .1% lows, and general frame stability, not averages."); per frame: part 3, section 3.5); `report_wait`
  is a per-frame GPU-ordered wait.
- **Frames queued** (`present\frames-queued-2.md`): with 1 queued, each frame takes the larger of stage B and GPU (the
  limiting side flipped 335 times in one capture); 2 hurt the lows three times, but is the default since 2026-12-16
  (the user's decision; smoother after HZB and parking); not tested where the GPU is the limit.
- **Mid-frame submit split** (`stage-b\submit-split.md`): predicted +1.2 % mean; built 2026-12-13; Deck "not a win".

### Draw translation cost on the CPU

Stage B took ~4.3 of a 4.8 ms heavy frame (N-17), 1.6-1.7 us a draw, no single dominant part. Method: rdtsc scopes per
part (`GOW3_SECTIONS`) and A/B inside one launch (a toggle every 20 s): at 175-185 fps single runs judged by feel
differed as much as the changes (T-W3d). Wins: **P1 dirty registers** scanned by word (countr_zero) instead of 1,664 bits
a draw: +8 % (114-123 -> 124-131), lows better (the user). **Texture-set memo** by 4 MiB region stamps: hit rate 83.6 ->
92.3 %. **Bulk descriptor copy** 0.337 -> 0.217 us a draw. **Sampler memo** 0.126 -> 0.041. **Fixed-size stream-class
table** (an `unordered_map` cleared at 262,144 entries): hitch frames 10-12 ms -> 0.5 ms; rule: no table on the hot thread
that grows or gets cleared. **Driver memory calls off the draw thread** (`caches\driver-memory-off-stage-b.md`): MSI
Afterburner's NVAPI polling held the driver lock up to 33 ms while stage B allocated or freed; frees moved to a worker,
chunks allocated ahead. **K2XPC [inferred]**: the NVIDIA overlay may poll the same way: check alloc/free on the queue
thread, and A/B with the overlay off. **Game-thread locks** (WPR): an O(n) rwlock list walk and a byte scan under global
locks; both fixed: +17 % median (T-R23).

### Uploads, readbacks and memory sync

- **Upload audit and ReBAR** (plan-frame-pacing-05): small read-only data (<= 16 KiB) into a ReBAR buffer (DEVICE_LOCAL
  | HOST_VISIBLE): one CPU copy, no GPU copy, no pass break; the rest staging plus a GPU copy, which ends the open render
  pass. "GPU reads system RAM" was a research item (every read crosses PCIe). The port wrote ~21 MB a frame (N-5).
- **Constant ring and ring reuse** (`stage-b\lineage-constant-ring.md`, `ring-reuse.md`, active): reuse a range with
  the same (address, size) within one guest command buffer (closed at writes, DMA, waits, semaphores): BAR writes 17.8 ->
  4.0 MB a frame; same-launch 1 %/0.1 % ~188/~153 vs ~179/~145. History: a 32 MiB ring ran full (raised to 96 MiB);
  spikes of 9-10 ms with the GPU partly idle, never explained, reuse off, then a stamp bug fixed (a full ring never
  retired), reuse on again. **K2XPC**: check whether its host-visible ring is system memory: then every index and
  constant fetch crosses PCIe.
- **`caches\S2.md`**: a range the CPU has not written since its last upload binds from VRAM with no copy; a written one
  is uploaded once, only with no render pass open; written again, it stays on per-bind copies. Before ~1.6 copies and
  ~5 KB a draw; panning ~185/150/125 (avg/1 %/0.1 %), "best so far". **K2XPC**: the closest analogue to the mirror.
- **`caches\upload-hash.md`** (default on Windows since 2026-12-16): dirty pages hashed (XXH3-64, fixed table); a page
  identical to its last upload is skipped: 2.7 MB a frame was 95-98 % byte-identical; 81-97 % skipped; audits 89,626
  equal, 0 different. Pitfalls: hashing through the read-protected mapping crashed (fixed via the backing view); every
  other writer must invalidate. **K2XPC**: the answer to "re-uploading the same data".
- **`caches\U2.md`**: write a page in place only if its newest GPU use has finished (a recorded but unsubmitted draw
  blocks too), else stage and copy. Correct, no gain on the Deck; never measured with ReBAR on Windows. **K2XPC**:
  exactly the mirror-overwrite case.
- **Write-fault downloads** (`caches\D2.md`, `D3.md`, `gpu-write-twins.md`, `fault-page-download.md`): a CPU write into a
  page the GPU wrote caused a full GPU wait, ~27 a second, up to 5.8 ms ("the regular microstutter"). D2 intercepts the
  game's memcpy/memset and queues exact bytes (27/s -> 0, stddev 1.1-1.5 -> 0.32-0.48 ms); D3 waits only for the
  submission that wrote the page; twins: stddev 0.56 -> 0.06 ms. **K2XPC**: "wait only for the batch that touched the
  page" applies to its mirror barrier.
- **Texture churn**: V3 (31 GB per 5 s re-uploaded: map ~70 -> ~200 fps); C3 (64+32 MiB per torch: "Massive
  improvement"); a never-stopped movie re-uploaded at 90 MiB/s. Tool: top re-uploaded images by bytes and dirty reason.

### Tried and dropped (GPU side)

`R1-stale-eop` (skip the end-of-pipe host copy wait: black flickering torches, reverted); P2 idle end-of-pipe skip (+2 %
but worst frames 29-42 ms); O2/O3 real queries (the game's wait); R4a (94 -> 75 fps); W3/W3b (moved the wait to the
flip; deadlock at boot); GPU-ordered fences (-36 %); async fences (ordering gaps); hot pages (33 fps and a GPU ring
timeout; its counter counted pages marked, not faults); userfaultfd (69.0 -> 62.4); small copies on copy threads (same or
worse: the cost is ordering, not where copies run); draw thread pinned to a core (worse pacing); L1 region buckets (no
difference); narrower barrier masks (-0.8 %). Not built (premise failed): ObtainBuffer memo, vertex-range trimming,
parallel recording, delta-draw.

### What to look at first for K2XPC (the agent's ranking, inferred)

1. What `report_wait` costs: main-thread ms per frame, reports waited on, and the latency from report decode ->
   submitted -> GPU done -> visible (O2d's method); the queue thread's idle waiting for game commands. One bounding launch
   answering reports "visible" at once: if GPU busy and lows rise, latency was the limit; watch for R4a's harder wait.
2. A CPU/GPU relay: Nsight Systems, GPU idle split into "nothing submitted" and "work queued"; frame time against
   GPU + queue thread rather than the larger of the two.
3. Barriers and pass breaks by cause (the mirror-overwrite barrier, per-draw vertex copies, texture uploads), counted per
   frame; drains and wait-for-idle share from Nsight Graphics GPU Trace; then copies out of passes, mirror pages written
   in place only when their last use finished.
4. Identical re-uploads: hash a sample of mirror pages and textures uploaded, count the byte-identical ones before
   building an upload hash.
5. Ring placement: the index/constant ring's memory type and Nsight's PCIe RX during draws; repeated (address, size)
   uploads within a command buffer before building reuse.

Main sources: `study-hzb-double-buffer.md`, `plan-frame-pacing\plan-frame-pacing-05-stages.md`,
`plan-frame-pacing\plan-frame-pacing-06-cpu-oscillation-waits-and-hitches.md`,
`plan-stage-b-split\plan-stage-b-split-21-t-hz4-hzb-remap.md`, `study-frame-cost-2026-10-29.md`, `patches\LANDMINES.md`.

## Part 2: CPU side, threads, guest sync, frame pacing, diagnostics, measuring

Paths relative to `%USERPROFILE%\MediEvil\kb\`. "[K2 inf]" marks the agent's inference for K2XPC, none of it measured.
MediEvil's stage B was the CPU limit in heavy views (~4.3 of 4.8 ms, T-P3, N-17).

### CPU and threads

- **Dedicated core, SMT sibling, interrupt core** (`patches/stage-b/stage-b-core.md`, `issues/graveyard-static-jitter.md`):
  dense jitter at a 237 cap with the GPU needing ~4.14 of 4.22 ms. Measured 2026-12-13: stage B ran the same instructions
  in jittery and flat stretches but slower when its SMT sibling was busy (8.80 M instructions/ms with the sibling idle,
  5.20 M with it busy, -41 %); the sibling was busy 50-59 % of stage B's time in long frames (two thirds the pipeline's
  own threads); graphics interrupts and DPCs (~145 ms/s) land on CPU 0, and frames with stage B on CPU 0 were >= 4.8 ms
  46-47 % of the time against 3-5 % elsewhere. `GOW3_STAGE_B_CORE=1` (one logical CPU of the last core, both removed from
  the default CPU sets, priority raised): stage B steady 3.37-3.74 ms, 0.1 % lows ~195-200; the user: "improved, not
  eliminated". But T-HZ4h (October) rejected it ("a lot of large stutters"), and December saw "one or two extra high
  amplitude stutters": rejected / opt-in; a dedicated core without the priority raise is still open. [K2 inf] up to six
  SPU workers, the PPU main thread, the queue thread and helpers share 8 cores / 16 threads; spinning workers can halve a
  pacing thread through its sibling: measure sibling occupancy before pinning.
- **Priorities**: presenting threads at `THREAD_PRIORITY_TIME_CRITICAL` in MMCSS "Games" (`patches/present/precise-limiter.md`;
  `SetCurrentThreadRealtime` had been a no-op): releases 8.333 / 8.334 ms apart, 1 % lows 112-117 (run); applies to a
  limiter or present thread. Draw-prep workers at IDLE were starved by other processes (claude.exe, git, sqlservr,
  MsMpEng, steamwebhelper): a warning for any helper K2XPC runs at idle priority.
- **Spinning vs sleeping: the wake rule matters, not spin against sleep.** `drain-hybrid` (up to 30 us of pause spin,
  then a futex sleep the producer wakes once, 2 packets early; seq_cst needed or it hangs): Deck 78.7 vs 77.9 fps, stage A
  CPU 76 % vs 112 %, `sched_yield` 0 vs 4,540 a frame; kept. `drain-sleep` (a wake on every packet): 60.7 vs 64.0,
  dropped. `signal-sleep` (one global notify woke each sleeper ~12 times): no gain. `signal-pause` (up to 200 us pause
  before yielding): one run each, 0.1 % lows 201-232 vs 180-229, "appears to be an improvement". [K2 inf] applies to
  SPURS worker idle loops, queue-thread and PPU waits: count wakes per wait and kernel entries per frame.
- **Locked counters and false sharing** (`patches/tooling/stats-counters-gated.md`, `patches/stage-b/cacheline-groups.md`):
  `lock incq` on every guest memcpy, locked adds per draw, an "enabled" flag on a line stage A wrote every draw. Each
  counter behind its own 64-byte flag: heavy stretches, 0.1 % low 133.9 -> 152.8, frames > 6 ms 18.5 -> 3.6 a minute;
  "cleaned up most of the remaining stutters". [K2 inf] look for statistics on hot syscall, draw and memcpy paths
  (K2XPC's own `stat_` counters are plain adds on one thread, but the fault counters are atomics).
- **Driver calls off the hot thread** (`patches/caches/driver-memory-off-stage-b.md`): a 33 ms hitch, `vkAllocateMemory`
  waiting on a kernel driver lock held by MSI Afterburner's NVAPI polling; a pool of 32 MB chunks allocated ahead and
  frees on a release thread; without Afterburner equal within noise; the user: lows higher with Afterburner closed.
  [K2 inf] monitoring tools can stall the queue thread.
- **Pipeline split**: decode apart from recording gave +19-32 % in the Bloodborne port; not measured on MediEvil; parallel
  recording never built. [K2 inf] only once the queue thread is shown to set the pace ("3.2 of 8.7 ms does not look full": **withdrawn 2026-12-22**: a sum of averages, which says nothing about frames that swing between 6 and 18 ms (the user: "the average, especially in these early stages, is deceptive. We want to look at .1% lows, and general frame stability, not averages."); per frame: part 3, section 3.5).

### Guest synchronisation in the runtime

- **Timer resolution and power throttling** (`patches/runtime/upstream-hitch-work.md`): `timeBeginPeriod(1)` for the
  process and power throttling off, with `IGNORE_TIMER_RESOLUTION` (Windows 11 drops the request for a hidden window):
  isolated single-frame stalls 5.3 a minute off vs 2.8 on (N-27), not verified alone. Applies directly (K2XPC calls
  `timeBeginPeriod(1)` on its vertical blank thread, `gcm.cpp`; power throttling not checked).
- **Precise timed waits** (`patches/runtime/cond-precise-timeout.md`): `WaitOnAddress` rounds a timed wait up to whole
  milliseconds; the game thread polled ~450 times a second, asking 0.50 ms (median) and getting 1.01 ms, 91 % timing out.
  ntdll `RtlWaitOnAddress` with 100 ns timeouts, `NtSetTimerResolution(0.5 ms)`, re-wait after an early timeout; read
  the sequence word under the mutex and bump it before waking. One launch each, all logs off: 0.1 % low 193.7 -> 227.7,
  1 % 220.4 -> 233.2; "B is legitimately better"; default on. [K2 inf] applies to sys_cond, event queue, semaphore,
  lwcond timeouts and `sys_timer_usleep`.
- **Guest rwlock registry** (`patches/runtime/R2.md`, `rwlock-fast-path.md`): handle checks walked a list under one
  global mutex (11.8 % of the main thread); a hash set (with R3): median 81.2 -> 94.7 fps (+17 %), p99 16.7 -> 14.6 ms,
  lows better (the user). Then a lock-free fast path: 90 -> 13.5 ns per lock+unlock, frame statistics unchanged. [K2 inf]
  lv2 ID to object lookups under a global lock, or heap work per syscall, would be the analogue.
- **The game waiting on GPU results**: the occlusion history of part 1, seen from the CPU (the hook removed the game's
  Sleep(0) spin, ~430,000 a second). Fences in GPU order: CPU and GPU alternate, -36 % (dropped). Early frame-end labels
  (`patches/stage-a/early-frame-eop.md`): Deck pacing stddev 2.2 -> 1.3-1.5 ms. [K2 inf] check that no RSX label or report
  forces CPU/GPU lockstep.

### Frame pacing, limiter and present

- **Frames-ahead bound** (`patches/present/frames-queued-2.md`): default 1 -> 2 on Windows on 2026-12-16 (overturning
  fix-inventory-11). At 1, the whole frame submitted at the flip held stage B to the GPU's finish of the previous frame:
  CPU lateness became GPU idle one for one. Nsight (2026-12-13): 1,541 idle gaps >= 150 us in 30 s, 77 % starting before
  stage B reached the flip, all ending ~23 us after a submission. The user at 2: "just an occasional blip". [K2 inf]
  K2XPC's queue may run two frames ahead of the display (`batch_wait` at the flip); check whether "reduced input delay"
  is such a bound.
- **Mid-frame submission** (`patches/stage-b/submit-split.md`): submit at N % of the previous frame's draws, only with no
  pass open; one PC run "no persistent jitter, random spikes"; Deck "not a win"; off. [K2 inf] promising where the GPU is
  half idle.
- **Limiters and present**: Reflex limiter (`patches/present/reflex.md`; `vkLatencySleepNV` right before present):
  "huge improvement" with VSync on a 240 Hz VRR panel. Precise limiter (a high-resolution waitable timer to the slot minus
  700 us, then a spin; never early): the old one released frames 6.3-10.4 ms apart at a 120 cap. Precise tick and inline
  present (only because UE4 starts its frames on vblank; Landmine 5: inert under a cap). VSync pacing, display lock
  (release 2 ms before the target vblank, verified), VRR caps (refresh - refresh^2/3600). Queue global priority LOW
  (NVIDIA's DXGI present layer copies first: HDR10 at 237, 0.1 % low 152.6 -> 188.8; verified; only with the GPU
  saturated). [K2 inf] check K2XPC's vblank and flip emulation the same way.

### Diagnostics worth porting

Flip trace (per-frame stage times, rows at exit, a `wall` row for ETW; `GOW3_FLIP_TRACE_SUBMITS` ties each GPU idle gap
to the submission that ended it); frame rows (per-frame counters at exit: K2XPC now has `KZ_TRANSFERS`); wait sites
(every guest wait by call site, requested vs actual time; measure in the guest calls, not a shared helper); mutex holders
with a thread sampler (who held the lock a thread waited on); WPR Jitter / JitterGpu with `etw_gpu_queue_frames.py`
(exec / idle with nothing queued / idle on a semaphore; needs HAGS); Nsight Systems `--trace=none` with GPU metrics;
PresentMon (msGPUActive); a live toggle file for same-launch A/Bs.

### Measuring method

- Judge only builds without periodic logging or overlays: release vs dev, frames > 6 ms 10.1 vs 68.6 a minute (verified);
  a 5 s report made a 7-9 ms frame; unbuffered printf writes per character (60-70 us a line vs 1.3 us); WPR's CPU profile
  took 10.5 % of the CPU; RTSS made the present call 0.17-0.22 ms vs 0.12. [K2 inf] K2XPC's log is unbuffered
  (`_IONBF`, `main.cpp`) and writes a `gpu: flip` line every 600 frames: cheap, but not nothing.
- A profiler-free stretch first, in the same session; one change per launch at the same spot, or a same-launch live A/B;
  repeat runs (fight frames > 6 ms vary 2x); report 0.1 % / 1 % lows, frames over X ms a minute and frame-time sd.
- RTSS's lows use a short window, its average a long one; read the NVIDIA overlay's average instead.
- Close background loads (VLC, a hung VS Code, TabTip, Afterburner each looked like port bugs).
- "GPU busy 96 %" still had SMs active only 76 %; a claimed ~9 % shorter GPU frame was -0.8 % (idle variance).

### Tried and dropped (CPU side)

- Runtime and threads: stage B on a dedicated core (stutters); core-scheduling cookie (66.4 vs 77-80); clock split;
  EPP performance; 2 prep workers; stage B spin; drain sleep; drain wake-ahead 6; signal sleep; texture helper (per-draw
  fork/join under ~7 us does not pay); parallel recording (not built); pool small copies; **PGO (spikes and 0.1 % lows
  worse)**; **x86-64-v3 / v4 (more spikes)**; L1 region buckets; uffd; pool prefill (faults 9k -> 437k per 5 s); U5 (not
  built). [K2 inf] K2XPC's player build is profile-guided and the code is built for x86-64-v3: an A/B of the development
  build (no PGO) against the player build at the same spot would show whether that holds here.
- Sync and submission: L4 re-kick; R1-stale-eop (black torch boxes); P2 idle EOP skip; W3 (wait moved to the flip, lows
  ~124 -> ~100); W3b (boot deadlock); async fences; GPU-ordered fences (-36 %); compute drains pipelined; barrier merge
  (broke glow); several stage B ideas dropped on the Bloodborne port's numbers; not built: S1 delta draw, S3 split
  descriptors, record-skip-identical, ObtainBuffer memo, trim vertex bindings.
- Occlusion: real query results (O2/O3); buffered 2 (R4a, 94 -> 75). Caches: hot pages; GPU-write subresources;
  tiny-target readback; clear skips upload (0 hits); lock-range. Present: newest-frame mode; one clock v1/v2; vblank sync
  (~52 fps under VRR); display trace via present_wait; present-side limiter (flicker); early label. UE4 / config: several
  cvars without effect; Mausoleum toggle-bisect (the method failed; tracing found the bug).

### Caveats in MediEvil's evidence

fix-inventory-12: narrow image stages -0.8 %, not ~9 %; two "dropped" items later reversed (effects resolution, ring
reuse); occlusion defaults changed; test IDs reused across docs. Landmines: 5 (the precise tick inert under the
defaults), 7 (E1's evidence is W2's), 8b (lows measured with the flip trace on mostly measure the trace), 8c / 8d
(release, dev and PGO builds are different programs).

### What to look at first for K2XPC (the agent's ranking, inferred)

1. **CPU/GPU lockstep through the occlusion spin** (its reason **withdrawn 2026-12-22**: a sum of averages, which says nothing about frames that swing between 6 and 18 ms (the user: "the average, especially in these early stages, is deceptive. We want to look at .1% lows, and general frame stability, not averages."); per frame: part 3, section 3.5): 4.1 ms GPU + 3.2 ms `draw()` ~ 7.3 of the
   8.7 ms frame matches T-O2b and U5-2 (turn-taking cost 30-36 %). Confirm per frame the main thread's spin against the queue thread's submit and
   the GPU's completion; then an "answer visible at once" A/B to bound it (not to ship). Fix candidates: results N frames
   old keyed by report identity (the HZB-remap pattern), or a rate-limited early submit of the query work.
2. **GPU idle at the frame boundary** from whole-frame submission or a frames-ahead bound: GPU idle gaps against submit
   times (nothing queued vs waiting on a semaphore); A/B "reduced input delay"; periodic mid-frame submits.
3. **Timed waits rounding up**: a wait-site table for lv2 cond / event queue / semaphore / usleep, requested vs actual;
   timer resolution and power throttling.
4. **Thread placement, SMT and interrupt contention**: per frame and thread, run time, ready delay, the sibling's busy
   share, overlap with CPU 0's DPCs; whether SPU workers spin.
5. **Runtime sync overhead on the PPU main thread**: sampled share in lv2 ID lookups, locks, allocation, shared counters.

Judge all of it in builds without overlays, with PresentMon and in-memory per-frame rows.

## Part 3: memory, uploads and readbacks: MediEvil's redesign, and K2XPC's counterpart

Read 2026-12-22, read only: MediEvil's `docs\fix-inventory\fix-inventory-04-memory-sync-uploads-and-readbacks.md`,
`docs\study-guest-memory-direct.md`, `docs\impl-u2-direct-arena-writes.md`, `docs\study-bloodborne-07-memory\` (01-02),
the cards `patches\caches\*.md` (upload-hash, hot-pages, uffd, S2, W2, D2, D3, gpu-write-twins, fault-page-download,
lineage-deferred-readbacks, V3, U2) and `patches\stage-b\` (lineage-constant-ring, ring-reuse, pool-small-copies,
deferred-copy-backing, disjoint-uploads, record-skip-identical); K2XPC's `runtime\src\gpu\watch.cpp`, `texture.cpp`,
`state.cpp` (`mirror`, the vertex blocks of a draw), `vk.cpp` (batches, rings, `record`). MediEvil's numbers are
MediEvil's (same PC, 4K); K2XPC's are the run of 2026-12-22 21:43 unless marked [code] (read, not measured) or
[inferred].

### 3.1 The model MediEvil started from, and the one it rebuilt it into

Inherited (shadPS4's copy model): guest memory is one pagefile-backed section mapped twice, an unprotected **backing
view** and the guest's views at fixed addresses; page tracking by `VirtualProtect` on the guest views; the GPU reads
VRAM copies: buffers in device-local **sparse arenas**, a 128 MiB ReBAR **stream buffer** copied on every bind for
read-only ranges up to 16 KiB, staging plus `vkCmdCopyBuffer` for arena uploads (each one ends the open render pass and
adds a barrier); textures and render targets are images; guest fences signal after the host copies queued before them.
Its failure modes, measured there: a CPU write into a page the GPU had written faulted and **downloaded with a full GPU
wait** (`DownloadMemory` -> `Finish()`): "the regular microstutter", ~40 a second, up to 5.8 ms each (T-SF1); resources
**rebuilt through guest memory** (volumes: ~9,760 expands and ~31 GB uploaded per 5 s); render targets **uploaded from
memory the pass was about to overwrite** (32-64 MB each); unchanged pages **uploaded again** whenever something marked
them (95-98 % byte-identical); small buffers **copied on every bind** (~620k copies, ~1.97 GB/s).

What MediEvil kept: the copy model (VRAM copies, page tracking). What it changed is every place where the model made a
thread **wait for the whole GPU**, **copy what had not changed**, or **copy what was about to be overwritten**. The rules
it ended with, each from a measured case:

1. **Never wait for the whole GPU for one page.** D3: the submission tick of the newest GPU write is kept per 64 KiB
   page; a download waits for that submission only and copies on a second queue of a compute-only family.
   fault-page-download (N-13): a faulting page whose GPU bytes are finished downloads alone, with no wait; a page with
   no GPU-written bytes needs no download at all (was: a 512 KiB window waiting for the newest GPU write anywhere in
   it). N-13: 0.1-0.6 ms of waits a second, against 127-158 ms when it oscillated 100 <-> 200 fps.
2. **Do not fault on writes that can be seen coming.** D2 / D2b: the runtime keeps a bitmap of shader-written pages;
   the guest's libc `memcpy` / `memset` / `memmove` into them hand their bytes to the buffer cache, written through the
   backing view (no fault) and queued as exact bytes for the GPU copy before the next draw. Downloads 27/s -> 0;
   heavy-view frame-time stddev 1.1-1.5 -> 0.32-0.48 ms; p99 10.9-13 -> 8.6-9.5 ms; the user: "a significant
   improvement".
3. **Do not download what the CPU is about to overwrite.** GPU write twins: a write fault into a page with at most
   16 KiB of unfinished GPU bytes keeps the guest's copy of those bytes as a twin and makes the page CPU-modified at
   once; uploads keep the GPU's bytes where the guest's still match the twin. Light-view stddev ~0.56 -> 0.06 ms, ~200
   fps 1 % lows. D1: an unmap drops GPU-written data instead of downloading it (never triggered in MediEvil).
4. **Do not upload what did not change; decide at the upload, by content.** upload-hash (default on Windows since
   2026-12-16): a CPU-marked page whose XXH3-64 equals the hash of its last upload (a fixed table of 2^18 slots, slot
   generations) is not uploaded. 2.7 MB a frame at the Graveyard, 95-98 % byte-identical; audits of about 565,000
   pages clean. Every other writer of the arena must forget the page's hash, or stale bytes are drawn. S2: a small
   read-only range the CPU has not written since its last upload binds from the arena (no copy, no pass break); one
   written again stays on per-bind copies. The **rejected** alternative is instructive: **hot pages** (pages written
   again and again left unprotected and re-uploaded on every binding) cost 33 fps in the Bloodborne test, and the
   "~760 faults a frame" behind it were pages marked, not signals: "count signals first". userfaultfd for cheaper
   faults: slower (69.0 -> 62.4 fps on the Deck); real write faults were ~1 a frame.
5. **Do not upload what the GPU is about to overwrite.** New images are Undefined until first use; a first use as a
   render or depth target skips the upload (N-11: no 32-64 MB render-target uploads; peaks 6.5-8.1 vs 12.5-14.1 MB/s).
   C3: the same after a guest unmap (torch spikes 19 -> 7-12 ms, "Massive improvement"). Parking: render targets an
   unmap frees are kept and handed back to the next image with the same address and geometry (95-100 % taken back;
   "the .1% lows in the heavy area are the best they've been").
6. **Do not rebuild resources through guest memory.** V3: a volume rendered slice by slice as a 2D array target and
   sampled as 3D is one image with an attachment-only 2D array view, not an expand and re-upload per switch. Map ~70 ->
   ~200 fps, heavy-view 1 % lows ~60 -> ~100. MediEvil's largest single memory win.
7. **Deduplicate per-draw constants within a command buffer.** Constant ring (96 MiB) with reuse: a range bound again
   with the same (address, size) in the same guest command buffer binds its first copy; the epoch closes at every packet
   that can change memory (WRITE_DATA, DMA, waits, semaphores, rewind). ReBAR writes 17.8 -> 4.0 MB a frame; same-launch
   1 % / 0.1 % ~188 / ~153 against ~179 / ~145.
8. **Write in place only once the GPU's last use is finished** (U2): per page the newest tick at which the GPU uses
   it; a recorded but unsubmitted use counts as unfinished; otherwise stage and copy. Correct; no gain on the Deck;
   never measured on the PC with ReBAR.
9. **Readbacks: deferred, and stale where the game allows.** Image downloads recorded at an end of pipe, published when
   the GPU passes them; a CPU touch waits for that copy only; stale mode: CPU reads see the copy published last, a
   frame late (the same idea as the HZB results 3-4 frames old of part 1). W2: the end-of-pipe host-copy wait only for
   the ranges the queued readbacks write.
10. **Keep the driver's memory calls off the recording thread** (image frees on a worker, residency from 32 MB chunks
    allocated ahead), and read deferred copies through the backing view, never the guest mapping (a fault there
    deadlocked).

### 3.2 The direction MediEvil studied and did not take: guest memory as GPU memory

The Bloodborne port's 0.7 "one memory model": the game's direct memory is Vulkan-visible system memory at the game's
own addresses, buffers bound in place, VRAM "mirrors" for hot data on discrete GPUs, writers announcing their writes
instead of page protection, fences and labels written by the GPU in stream order. Its numbers (theirs): everything in
place with no VRAM copies 48 against 210 fps (RX 7800 XT); GPU writes into host memory 60-70 against ~200; all guest
memory in ReBAR VRAM 9-18 fps (the CPU reading it over PCIe); constants read in place: parsing 0.8 us a draw faster,
GPU +3 %, the same fps. MediEvil's answer (`study-guest-memory-direct.md`): no as a whole; the only class worth reading
in place is small read-only buffers, at 2-10 % of a stage at best, and in-place reads need fences that wait for the GPU
to finish, which cost it more than 10 % (the GPU runs about a frame behind). U5 rejected, not built. The lesson for a
discrete GPU: **what the GPU reads often lives in VRAM, tracked; only cold or once-a-frame data may be read over PCIe.**

### 3.3 K2XPC's model, read in its code [code]

- **Page watch** (`watch.cpp`): every 4 KB page of guest memory is FREE, ARMED (write-protected: the renderer has a
  copy) or GPU (no access: the newest contents are on the GPU, in a surface). A write fault on an ARMED page opens its
  whole **64 KB group** (16 pages) and bumps their generations, so everything cached from those 16 pages is checked
  again. A page that faulted more than 6 times is **never protected again** ("hot"): what depends on it must compare
  contents instead. Pages of shared memory (0x30000000-0xBFFFFFFF, mapped at several addresses) are never protected.
  A guest thread touching a GPU page waits until the queue thread has brought the page back (`watch_service`,
  `surface_flush_page`): a synchronous readback, like MediEvil's write-fault downloads.
- **Textures** (`texture.cpp`, `texture_get`): checked by the sum of their pages' generations; when it changed, the
  texture's bytes are **hashed and uploaded only if the hash differs**: MediEvil's rule 4, already, per texture. A
  texture on hot pages is hashed once every `guest_tick`. An upload into an image a batch still reads goes into another
  image (no wait). Uploads run at the start of their batch, after a barrier that waits for earlier fragment work only
  when marked.
- **The mirror** (`state.cpp`, `mirror`): a VRAM copy of the RSX's local memory for vertex data, by 4 KB page; a page is
  copied again (4 KB through the host ring, then `vkCmdCopyBuffer`) when its generation changed. A page still read by a
  batch the GPU has not finished sets `pre_waits`: a barrier before the batch's copies that waits for all earlier vertex
  and transfer work (MediEvil's rule 8 is the finer version: per page, the last use).
- **Vertex data the mirror does not take** (`state.cpp`, the draw's vertex blocks; `vk.cpp`, `vring_alloc`, `record`):
  vertices in main memory, or in local-memory pages that are hot or changed within the batch, are **copied for every
  draw**: memcpy into a host-visible staging ring (on the chore threads above 192 bytes), then the batch's whole staging
  range is copied to VRAM by one `vkCmdCopyBuffer` before its draws. No reuse between draws, not even of the same range
  in the same frame: MediEvil's "copied on every bind" before S2, upload-hash and ring reuse.
- **Index data and constants** (`ring_alloc`): written for every draw into a host-visible ring that the GPU reads **in
  place, over PCIe**, as index buffer and uniform buffers: the Bloodborne port's "constants in place" (the same fps,
  GPU +3 %), applied to indices too.
- **Surfaces** (`surface.cpp`): render targets live on the GPU; guest memory is updated only when something reads it
  (`surfaces_flush`, `surface_textures`); pages under them are GPU pages.
- **Occlusion reports** (`state.cpp`, `report_wait`, `deliver`, `closing`): pixel counts are read when the batch that
  counted them retires; the engine's main thread spins until then (part 1: MediEvil's HZB results 3-4 frames old).

### 3.4 MediEvil's rules against K2XPC's counterparts

| MediEvil rule (3.1) | K2XPC today [code] | In the 2026-12-22 21:43 run, in the level (per frame) |
|---|---|---|
| 1. no whole-GPU wait for one page | a guest touch of a GPU page waits for the queue thread's flush of that page | flushes 0, read faults 0 |
| 2. no fault on writes seen coming | none: every write to an armed page faults, and opens 64 KB | write faults 0.6-2.7 a frame (8.6 in the timeline's slow frames, 6.1 in its middle ones) |
| 3. no download of what the CPU overwrites | none | no downloads to save |
| 4. no upload of what did not change | textures: yes (hash); mirror pages: by generation, no hash; per-draw vertex staging: copies every draw | textures ~0.13-0.25 MB; mirror ~0; **vertex staging 10.2 MB** (1.17 GB/s), equal in slow and typical frames; identical share not counted |
| 5. no upload of what the GPU overwrites | surfaces are prepared from guest memory unless the pass overwrites all (`surface_prepare`) | surface loads ~0 |
| 6. no rebuilds through guest memory | not looked at | surface bytes ~0 |
| 7. per-command-buffer constant reuse | none: index and constants written per draw, read over PCIe | index 2.9 MB, constants 1.1 MB a frame |
| 8. in place only after the last use | `pre_waits`: a batch-wide barrier | pre_waits 0 |
| 9. deferred / stale readbacks | occlusion: results when the batch retires, the main thread spins | pixel-count waits 0.07-0.33 ms in the slowest frames, ~0 in the middle |
| 10. driver calls off the hot thread | image pool, light-probe reclaim (`texture.cpp`) | not measured |

### 3.5 What that says, and what it does not [inferred unless marked]

- Measured: at this spot the paths behind MediEvil's largest memory wins (full GPU waits on faults, rebuilds,
  render-target uploads, readbacks) carry nothing; the slow frames move the same data as the typical ones, with the
  same GPU time; what grows in them is the SPU jobs' time, the queue thread's `draw()` and the main thread's waits
  (work item gpu-half-busy-uneven-frames). So at this spot the memory paths are not what tells the slowest frames
  from typical ones. (Corrected 2026-12-22, after the user: "if the GPU or CPU are waiting on that data, you could
  end up with those transfers taking up multiple mS of the frametime". The same transfers in every frame can still
  set the pace of every frame. Nsight capture 1: the GPU reads ~20 MB a frame over PCIe, ~80 % of it while drawing;
  copies take 0.6 ms a frame as compute; the CPU side waits ~1 ms for each of 22 block labels a frame. The work
  item has the numbers.)
- What remains is a steady cost, not a spike: 10.2 MB a frame of vertex data copied for every draw (CPU memcpy on the
  chore threads, which share the 8 cores with the 6 SPU workers, the main thread and the queue thread), and ~4 MB a
  frame of index and constant data the GPU reads over PCIe. MediEvil's rules 4 and 7 are the ones that match it. Their
  first step there was a count, not a build: how much of it is byte-identical (upload-hash audit), and where it comes
  from (main memory, hot pages, pages changed in the batch).
- Other spots and other levels may differ: this is one run at one spot.

### 3.6 Read next in MediEvil if the count says so

`patches\caches\upload-hash.md` (invariants: who must forget a hash), `patches\caches\S2.md` (promotion outside a
render pass), `patches\stage-b\ring-reuse.md` (which packets close an epoch), `patches\caches\U2.md` (use ticks),
`docs\plan-frame-pacing\plan-frame-pacing-05-stages.md` ("Upload audit", "Buffer copies and Resizable BAR / SAM").

## The cost of a draw, read again (2026-12-31)

The user: "Can you double check the MediEvil documentation? I think there were a few other ways we optimized the draw recorder. I recall a way we saved time on render target constants? I also recall us adding an additional ring buffer so some functions could be re-used. I do believe there were multiple optimizations done to reduce the amount of render targets". All 56 cards of its `patches/stage-b`, the per-draw study, the native studies and the two rounds in `parallel_gpu.md` were read. "Inherited": measured in the port it descends from, another game.

| What it does there | Measured there | Here (3,472 draws at the bridge, [data](data/bridge-2026-12-31.txt)) |
|---|---|---|
| **Render-state memory**: while the pass the draw before opened is still open and its targets are the same, nothing about targets is looked up again | inherited: 90 % hits, 111.8 to 122.1 fps (+9 %) | **missing.** `targets()` and `surface_prepare` run for every draw, each target is searched in a list of all surfaces; unchanged in 96 % |
| **Constant ring**: the stage that reads the commands copies the constants, the drawing stage only binds them | inherited: +11 % | the drawing thread copies them: 876 KB for vertex, 778 KB for fragment programs a frame |
| **Ring reuse**: the same constants again within one command buffer use the first copy | 81 % reused; 1 % / 0.1 % low 179 / 145 to 188 / 153 | **missing.** Vertex constants unchanged in 972 draws (28 %), the fragment program's in 1,983 (57 %); a program at an address used before in the frame 2,822 (81 %) |
| **Texture-set memory**: the whole set of a draw by its registers | inherited: +5.6 %; its hit rate 84 to 92 % later | in part: each texture is remembered, the set is not; unchanged in 64 % |
| **Changed registers by word**, only these go to the drawing stage | +8 % | the reader leaves out unchanged writes ([[queue-stages]]), but nobody notes which group changed: all state is worked out anew, unchanged in 80 % |
| Prepared draws: helpers work out draws ahead, checked before use | inherited: +11.5 %, later +28 % | missing; a hint only, each one checked. Helpers that take single draws while the drawing stage waits did not pay ("texture-helper") |
| "Run replay" / "delta draw": the draw before with only its mesh and constants exchanged | never built, estimated 0.25 to 0.35 ms (PC), 0.6 to 1.2 ms (Deck) | fits better here: 1,399 shadow draws one after the other with one program and one state |
| Fewer pass breaks: no barrier for a read after a read, depth read where it is bound | fights: 1 % / 0.1 % low 107.6 / 100.5 to 119.7 / 117.4 | small: 80 to 84 passes a frame here, some 300 there |
| Fewer draws: prepass off (600), preshadows off (260 to 445), culling, one particle pass (194) | "The port's large draw-count wins all came from making the game draw less" | [[hzb]], [[shadow-small]] |

Not to be repeated from there: a helper for each draw's textures, skipping only the pipeline bind (worth nothing), small copies on copy threads, a core of its own for the stage by itself.

**A core of its own, there** (its card stage-b-core; the same PC): one core's both halves kept free for the stage, by CPU sets. Draws 4 % cheaper in normal frames, slow frames as slow as before; the 99th percentile 7.28 to 7.95 ms; the user: "a lot of large stutters", 1 % and 0.1 % lows worse. Off. Later counters there: 8.80 million instructions a ms with the other half of the core idle, 5.20 with it busy.
Here, pinned from outside for 48 s: 1 % low 216.7 to 237.0, 0.1 % 189.5 to 190.0 at the screen, and the frames as the game makes them less even. Not contradictory: the workers lose a core in both.
