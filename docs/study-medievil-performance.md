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
  **K2XPC [inferred]**: 8.7 ms ~ 4.1 GPU + 3.2 queue thread + the rest looks like such a relay; `report_wait` is a
  per-frame GPU-ordered wait.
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

## Part 2: CPU side, threads, frame pacing, diagnostics, measuring

Being written (2026-12-22): the second agent's report.
