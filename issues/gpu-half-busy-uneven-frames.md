---
id: gpu-half-busy-uneven-frames
kind: issue
title: "In a level: about 115 fps, 0.1 % lows 66 and highs over 150, with the GPU only about 50 % busy"
state: done
priority: high
opened: 2026-12-22
updated: 2027-01-02
cards:
  - "[[lights-early]]"
  - "[[frame-transfers]]"
  - "[[ring-vram]]"
  - "[[vertex-vram]]"
  - "[[vertex-keep]]"
  - "[[task-footprint]]"
  - "[[early-block-labels]]"
  - "[[wait-audit]]"
  - "[[log-memory]]"
  - "[[wake-few]]"
  - "[[occlusion-old-counts]]"
  - "[[ray-split]]"
docs:
  - building-and-tools.md
  - study-medievil-performance.md
issues:
  - "[[performance-fixes]]"
---
## Now (2027-01-02): done

This was the first question, on upstream 1.0.6 to 1.0.9, and it is answered: frames waited for SPU work and the logic tick, not for the card. Each cause has a card or an item of its own by now.
On this PC 0.2.0 holds 237.0 fps as 1 % low in all six test scenes, 0.1 % low 229 to 237 (one run each, [release 0.2.0](../docs/data/release-0.2.0-2027-01-01.txt), part 2).
What follows it: [[gpu-underused]] (the card), [[deck-battle]] and [[giant-ticks]] (the processor, on the Steam Deck).

## Before (2026-12-23)

**The next large step was tried and won nothing yet ([[cpu-one-frame-ahead]]): the SPU workers are full. What fills them, half of it particles, comes first: [[spu-work-on-the-gpu]].**

**Next: [[main-thread-waits]]**, the particle update that every frame waits for, and the logic tick.

### Where a frame is timed: before the limiter, as RTSS's graph (corrected 2026-12-23, 20:50)

The user, with a picture of RTSS's graph (1 % low 125, 0.1 % low 108, a spike every tick): "I'm not seeing the same .1% lows you say you measured". Right: `tools/k2xauto.py` timed frames where the present call
**returns**, after RTSS has held them. In the smoky view that is the same; in the light view, at the limit, it hides every spike shorter than the time in hand. **All light-view numbers of the automatic runs
before this are after the limiter.** The tool now gives both, the ones before the limiter first. Also: its 12 s right after turning are a quiet stretch; the user's minute there had some with 4.45 ms frames.

Light view before the limiter ([data](../docs/data/before-limiter-2026-12-23.txt)), 1 % low: upstream's default 95 109 143, `KZ_ASIDE=1` 164 160 163, with the ray split 149 (one run), with the early lights 162 159, with the ray memory
167. (Withdrawn: that RTSS's lows count from its start. The user, 2026-12-23: "RTSS using a rolling calculation [...] based on the last couple seconds". The seconds before the picture give 1 % lows of 123 to 138 fps in our data, RTSS showed 125.)

**What the spikes are:** in the user's run 11 to 16 a second, 1.8 to 2.5 ms over the middle, in step with 66.7 ms: the logic tick on the main thread. In these frames it hardly waits for the card or the draw lists (0.2 ms), but
0.69 ms at 4FBEB8 (0.06 in the others). That wait comes 30 times a second, 0.80 ms each (p90 1.05), and where the jobs were recorded it mostly ends when elf01 does (44 of 65), which works 0.5 ms in it.

### Lights and shadows beside the geometry: the first cut in the chain (`KZ_LIGHTS_EARLY=1`, evening, one run each)

Card [[lights-early]], [data](../docs/data/auto-2026-12-23.txt) ("stack"), on `KZ_ASIDE=1,KZ_RAY_SPLIT=32`:

| | smoky: p50, 1 % / 0.1 % low, frame to frame p99 | light: the same |
|---|---|---|
| without | 6.80 ms, 119 / 109 fps, 1.92 ms | 4.66 ms, 150 / 136 fps, 2.18 ms |
| **with** | **6.22 ms, 127 / 117 fps**, 2.25 ms | **4.22 ms (RTSS's limit), 199 / 171 fps, 0.98 ms** |
| with, and the three data paths (`KZ_VERTEX_VRAM`, `KZ_RING_VRAM`, `KZ_VERTEX_KEEP=2`) | 6.29 ms, 128 fps (1 %), 2.20 ms | 4.22 ms, 175 fps (1 %), 1.39 ms |
| with, `KZ_ASIDE=2` | 6.12 ms, 113 fps (1 %), 3.74 ms | 4.22 ms, 152 fps (1 %), 2.23 ms |

- The main thread waits 2.43 ms for the tasks instead of 3.21 (smoky), and now 0.35 ms for the card's side instead of 0.03: a first sign that the card's side
  becomes the next limit when the chain gets shorter.
- **A second run was lower** (smoky 122 / 112 fps, 2.71 ms; light 171 / 139 fps, 1.76 ms): the middle frame is shorter for sure, the lows at the smoky spot are not better, and its
  frame-to-frame value is higher in both; not known why. One level, not played by the user yet.
- **The data paths**, three runs each without the early start: card time at the smoky spot 3.09 ms, with VERTEX_VRAM 2.94, RING_VRAM 2.84, VERTEX_KEEP 2.99,
  OCCLUSION 3.06; no clear gain in the lows. All three with the early start: 2.81 smoky, 2.72 light. They give the card room, which nothing uses yet.

### The lights wait for the geometry for nothing: what they need is there 2 ms before (evening)

[Data](../docs/data/lights-2026-12-23.txt). The 8 bytes that elf09 takes from elf08 (below) are **the address of a list and the number of its entries** (26 to 36 at the
smoky spot; by what elf09 reads next, the visible lights). **Measured:**
- The **first elf13** writes the list, in 73 of 73 chains, exactly as long as the count says. elf08 does not read it.
- Address and count stand in elf13's own output, side by side, in 70 of 70 chains, 1.96 ms (p50) before elf08 ends. elf08 only copies them, 4 us before its end.
- elf09 writes its commands into blocks of its own, not behind elf08's. Its start arguments are places in the same structure, the same each frame.
- So elf09, and with it the second elf13 and elf06, **could begin with elf08 instead of after it**: at best 0.88 ms of 7 at the smoky spot, 0.48 of 4 in the light view.

This corrects what stands below: the two words are not the push buffer's place, and nothing of elf09 has to be held back.

**Built since: [[lights-early]].** As proposed: when elf11 has started its tasks, the runtime copies the two words as elf08 would, starts elf09 itself, and lets elf08's own
start of it pass without effect. To be proven by it: that the card takes the commands in the same order, and that the main thread's two counters (011F4400,
011F4480) reach zero only at the end of all.

### Repeated by themselves: `KZ_ASIDE=1` and the ray split hold (evening, three runs each, in turns)

[Data](../docs/data/auto-2026-12-23.txt), `tools/k2xauto.py`, upstream 1.0.9 with our `work`. Each number is a run:

| smoky view | 1 % low, fps | 0.1 % low | frame to frame, p99 ms | frame, p50 ms |
|---|---|---|---|---|
| `KZ_ASIDE=2` (upstream's default) | 112 109 72 | 99 96 64 | 3.61 3.49 3.96 | **6.35 6.47 6.87** |
| `KZ_ASIDE=1` (six runs) | 111 113 111, 114 114 116 | 100 97 98, 104 104 107 | 2.44 2.28 2.28, 2.19 2.07 2.07 | 6.87 6.83 7.01, 6.82 6.96 6.84 |
| **and `KZ_RAY_SPLIT=32`** | **122 122 122** | **116 115 112** | **1.90 1.86 1.90** | 6.70 6.74 6.90 |
| `KZ_ASIDE=2`, `KZ_RAY_SPLIT=32` | 118 118 118 | 109 105 112 | 3.15 3.02 3.10 | 6.36 6.45 6.58 |

- Light view: `KZ_ASIDE=1` every run better than every run of the default (1 % low 173 165 170 against 95 108 143); with the ray split 169 158 157 against
  141 161 140 without it, not every run.
- **What it costs**: at the smoky spot the middle frame is 0.4 ms longer with `KZ_ASIDE=1`; the ray split wins back 0.1. With 2 the main thread waits more for the card's
  side (0.4 to 0.6 ms) and less for the tasks (2.1 against 3.1 ms). Why is not known yet.
- The default has bad runs now and then (72 fps); none of the others had one.
- The ray split ran with its check complete (every transfer): no line of it in nine logs.

### The shadow tasks need nothing of the geometry's, the lights 8 bytes (run of 17:37)

[Data](../docs/data/touch-2026-12-23.txt), card [[task-footprint]]. The user's aim: "I am hoping we can make it so the GPU and CPU are not running in
lockstep, that is probably the biggest potential win here", and "anything that cuts GPU time is worth keeping". **Measured**, 633 whole chains, both views:
- elf13 again (what the shadow maps see) and elf06 (their draw lists) read **nothing** that elf08 (geometry) wrote, but for blocks of frame memory that
  the allocator had given out again. They do need elf09 (lights): it writes their parameters and starts them, 13.5 us (p50) after it begins.
- elf09 reads **8 bytes** of elf08's: two words at 22BE82BC, which elf08 stores 4 us before its end, in the 2,592 bytes that elf09 reads first. It
  touches nothing else that elf08 wrote. By the code of elf08 they are its push buffer writer's place at the end [read, not proven]. Where elf09
  uses them is **not known**.
- elf08 writes nothing that the three read, and they write nothing that it reads.
- **At best**, the lights begun beside elf08 and only their end kept for after it: the chain ends **0.88 ms sooner at the smoky spot (p10 0.82), 0.48 in the
  light view**. The recorder makes these frames slower, so a little less in play.

**What follows from the aim of a card one frame behind:** the main thread's waits for pixel counts (`KZ_OCCLUSION`) and the labels that give memory back
(`KZ_EARLY_BLOCKS`) cost nothing now because the card is at the CPU's heels. They are what would tie the two together again once it is not. So
these two stay, and `KZ_VERTEX_VRAM` (15 to 20 % less card time).

**Proposed, not built:** elf09 begun when elf11 has ended; held before it uses the two words until elf08 has stored them. First to find out: where it uses
them.

### With time to spare the frames are perfectly even: RTSS at 120 (run of 16:20)

[Data](../docs/data/rtss120-2026-12-23.txt), `tools/k2xpace.py`. **Measured**, light view, what leaves the game (vkQueuePresent returns):

| | frames | 1 % / 0.1 % low | from one frame to the next, p99 |
|---|---|---|---|
| **RTSS at 120** | 12,001 | **120.0 / 119.8 fps** (8.33 to 8.35 ms) | **0.01 ms** |
| RTSS at 237, four stretches without other switches | 5,616 to 17,718 | 173 to 213 / 147 to 182 | 0.67 to 1.79 |
| RTSS off | 9,126 | 151 / 126 | 3.08 |

- **Confirmed for the light view**: the 15 Hz ticks go unseen when a frame has time to spare (it is held 5.0 to 6.3 ms in the present call). The
  smoky spot was in this run for a few seconds of loading only: not shown there.
- **A mistake in the measuring, corrected:** KZ_FRAMES, KZ_TRANSFERS and k2xframes.py take a flip's time **before** the present call. Under a
  limiter that waits inside it, that shows a jitter the screen never got (this run: 106 / 101 fps by them). Every light run with RTSS on was
  judged so; the smoky ones reached no limit and stand.
- By the right measure `KZ_VERTEX_KEEP=2` still shows no gain: 204 and 215 fps (1 % low) against 173 to 213 without, the same view, within one run.
- **All three moments** (the user: "For frame pacing, we should be looking both at when frames start, finish, and when presented is declared. For
  actual perception of smoothness, even present calls is usually the deciding factor, but all of the data can be relevant to the
  investigation."). At 120, 1 to 99 %: the main thread starts a frame every 7.28 to 9.53 ms, the card finishes one every 7.88 to 8.77, the present
  call returns every 8.33 to 8.34. So each stage evens out the one before. The game's own clock may follow the uneven start [not looked at].
- **What a tick is, in a light view with both switches on** (samples; shares of its extra time): updates of the game's objects under sub_0027C838
  about 40 %; the physics step sub_004E6CD0 24 %, nearly all of it waiting (for a job list, for the Havok tasks); sub_0067B760 16 %. So a quarter of a tick is
  waiting, the rest is work of the main thread.

**Next:** which tasks of the chain need each other (card [[task-footprint]], built, not run): one run through both views.
**After that, the tick** (the user: "it is worth looking at making that work smaller, parallelizing it, or hiding the latency (or all of the above)").
Hiding: time to spare does it (above). Smaller: its waits first, a quarter of it. Side by side: which of the objects' updates touch each other is not
known, and the main thread's accesses cannot be recorded like an SPU program's.

### What sets the frame time: one chain, main thread, then the draw-list tasks one after another (read 2026-12-23)

[Data](../docs/data/chain-2026-12-23.txt), `tools/k2xchain.py`. The user: "That synchronous work where the GPU is waiting on work the CPU is
doing is the exact kind of thing that kills performance. [...] Hiding the penalty of that GPU to CPU communication is a big part of porting
things over." **Measured**, medians, from the moment the main thread begins a frame:

| | smoky spot, ms | light view, ms |
|---|---|---|
| main thread alone, until the first task | 0 to 2.65 | 0 to 2.18 |
| elf13, visible surfaces | 2.65 to 3.63 | 2.18 to 2.55 |
| elf11, scheduler | 3.64 to 3.70 | 2.56 to 2.59 |
| **elf08, geometry draw lists** (two elf07 beside it, done early) | 3.79 to **6.23** (p90 of its length 3.15) | 2.72 to 3.48 |
| elf09, lights | 6.22 to 6.32 | 3.48 to 3.53 |
| elf13 again, for the shadow maps | 6.25 to 6.57 | 3.52 to 3.75 |
| elf06, shadow map draw lists | to 6.97 | to 3.93 |
| the loop | 7.02 | 3.97 |

- The wait at 627CC is not for all SPU jobs, as written below, but for this group: **elf06 ends it in 97 % of the cases at the smoky spot, 89 and
  91 % in light views.** Ray casts and particles run beside it.
- Upstream knows the chain (`docs\STATUS.md`: "one chain per frame, main thread 1.9 ms -> elf13 0.7 -> elf08 1.3 -> elf09/elf06 0.4. More workers do
  not shorten it") and tried other things on it; not whether each step needs the one before.
- **Elf09 and the second elf13 begin within 0.03 ms of each other, when elf08 ends.** So the shadow maps do not wait for the lights but for the
  end of elf08's group. Whether they need anything elf08 writes is **not known**.

**Proposed, not built:**
1. Record what each of these tasks reads and writes (every transfer, some frames, in memory, off by default). If elf09, elf13 and elf06 read
   nothing that elf08 writes, and write nothing that it reads, they could run beside it: at best 0.75 ms of 7.0 and 0.45 of 4.0.
2. Faster SPU code: elf13 and elf08 are 3.5 of the 7 ms, one thread each (the scalar loads of the recompiler: four instructions where one
   might do). Needs a rebuild of the game code.
3. Not first: the main thread's next frame beside the end of this one. What the PPU touches cannot be recorded the same way.

### The CPU never runs ahead: main thread and card work on the same frame (2026-12-23, read from the light runs and split-fixed)

The user: "In Medievil, things are set up to let the CPU run ahead, to the GPU is always one frame behind and as long as they take the
same amount of time to complete their frame, neither waits for the other." And on K2XPC's own limiter: "That "holding the thread back"
behavior could cause uneven frame pacing itself if it's a significant amount of time." **Measured** (`tools/k2xahead.py`,
[data](../docs/data/light-2026-12-23.txt)):

| | main thread begins its next frame before the next flip, p50 | ticks nobody sees |
|---|---|---|
| light views, no limit | 0.42 and 0.45 ms (frames of 4.0) | 7 of 569, 4 of 450 |
| light views, RTSS at 237, flat stretches | 1.07 and 1.15 ms | 85 of 150, 129 of 165 |
| smoky spot | 0.60 ms (frames of 7.0) | 396 of 900 |

- Without a limit 96 to 97 % of the ticks are seen in the very next frame shown. Even in the flat stretches it is about 1.1 ms ahead, no
  whole frame ("a frame in hand", below, says too much).
- **Why:** the engine waits for a group of SPU tasks (above; not all jobs, as first written) (sub_62720, 627CC) before it begins the next, and the queue thread takes the
  commands while jobs still write them. So main thread and jobs come one after the other, the card is at their heels, and nothing can
  pile up while they are the slower side. At 627CC the main thread idles 1.0 to 1.3 ms of 4.0 to 4.5 in light views, 2.6 to 3.2 of 7 at
  the smoky spot.
- **K2XPC's own hold-back** (`input_soon`): off when UNCAPPED, so in none of the runs so far. With its own limit it is on; upstream measured
  "at 120 fps frames come a little less evenly (99% 8.8 -> 9.2 ms)" (`docs\INPUT.md`).

**Next, to read before anything is built:** what the main thread waits for at 627CC. If its next frame could begin while the last jobs of
this one run, up to that idle time could go. The danger: the next frame's work may touch what those jobs still read or write.

### The spikes are the game's 15 Hz logic tick; a frame in hand hides them (light runs of 02:35 to 02:42)

[Data](../docs/data/light-2026-12-23.txt). The user: "in the second run and the third, there were stretches of the frametime graph that
were almost flat, with more infrequent spikes, and then that same pattern would come back. It might exist, but I never noticed it
in previous runs." **Found:**
- **What comes every 66.7 ms is the engine's logic tick** (upstream's `docs\INPUT.md`: "once per 15 Hz logic tick"): the main thread
  does it between two frames, physics step included. In the samples of 00:41 (smoky spot, before the two switches) a loop with a
  tick has the most extra time under sub_004E6CD0, and most of that is a silent wait for a job list (622C0 -> 3CB818).
- **Measured: the main thread has two states.** Flat: it is ahead (by about 1.1 ms, see above) and waits for the card's side (48B18, 1.2 to 1.4 ms a frame);
  in single windows 0.5 to 5 spikes a second. Spiky: it waits for the SPU jobs of the frame (627CC, 1.0 to 1.3 ms) and is never ahead;
  15 to 25 a second. Across the windows at the limit below, spikes go with the time in 627CC: correlation 0.80 and 0.90.
- **Inferred:** with a frame in hand a tick of about 2 ms is made up before anyone sees it. To get ahead, the chain of main thread and jobs
  must take less than the frame limit gives it. In these views it took 3.8 to 4.5 ms, the limit was 4.21.
- **The limit of 237 fps is the user's RTSS** (Reflex mode, for the variable refresh): `vkQueuePresent` holds the queue then (1.3 to
  3.6 ms a frame). The user, 2026-12-23: "I alt tabbed during the runs to check RTSS. I have RTSS set the game to 237 (for VRR). Because
  the oscilations looked like they could be two limniters fighting, I alt+tabbed to turn it off (it didn't make a difference). RTSS is
  in reflex mode, which gives the best result in my testing with MediEvil and other games." So: off 64 s into light-occ, on 64 s into
  light-keep, each time with a frame of 70 to 80 ms from Alt+Tab. K2XPC was UNCAPPED: one limiter, and the spikes come with it and without.
  All flat stretches lie where it was on.
- **Neither switch lowers a spike**: 1.4 to 2.0 ms high in all three runs, also without any wait for a pixel count (`KZ_OCCLUSION=2`):
  that wait only shows where the delay ends up. The views differed (761, 687, 662 draws), so nothing finer can be read.
- `KZ_VERTEX_KEEP=2` works (card [[vertex-keep]]) and saves next to nothing: 1.85 us a draw, 1.90 and 1.83 without.

**Next:** (1) RTSS at 120, K2XPC UNCAPPED as before (one change; K2XPC's own limit also holds the main thread back before it reads
the input, `input_soon`, which works against a frame in hand), at the smoky spot and in a light view: if the inference holds, the
frames are nearly flat in both; (2) the
main thread sampled in a light view with both switches on: what of a tick is work and what is waiting.

### In light views a spike every 66.7 ms, and the main thread waits for pixel counts in it (run of 02:08, through a fight)

[Data](../docs/data/fight-2026-12-23.txt). The user: "I did notice in a "light" view where the max FPS is quite high, there is a
verry distinc pattern. possibly other things we already investigated but set aside, or maybe the uploads." And: "The framefrate
stability was better in that run than when we first started." 55,080 frames, no crash, nothing looked wrong. **Measured:**
- **15 times a second, to a tenth of a millisecond** (66.7 ms, three views): a frame of about 7 ms among frames of 4.5 to 4.9.
  In the smoky view the same rhythm is there, lower (+1.2 ms).
- **The main thread waits for a pixel count of the card in 64 % of the spikes**, 0.35 to 0.45 ms (p50), up to 3; in the frames around
  them in 0 to 2 %. That is what `KZ_OCCLUSION=2` takes away ([occlusion-query-latency](occlusion-query-latency.md)).
- The rest of the 2.1 ms: the main thread is busy longer (about 2 ms in no recorded wait), the queue waits for commands 2.3 ms
  longer, the card is idle for that time. The same rhythm as the physics step (elf00, elf01).
- Uploads do not make the spikes: the same in them and around them.

The three runs that followed are above.

### Long ray jobs cut (`KZ_ASIDE=1,KZ_RAY_SPLIT=32`): the waits for the rays more than halved, the lows a little better (run of 02:02)

[Data](../docs/data/ray-split-2026-12-23.txt), card [[ray-split]]. **Measured**, one run each at the same spot:

| | default | `KZ_ASIDE=1` | and `KZ_RAY_SPLIT=32` |
|---|---|---|---|
| 1 % / 0.1 % low | 89.1 / 77.1 fps | 108.7 / 97.0 | **113.1 / 102.5** |
| frame to frame, p99 | 4.20 ms | 2.41 | 2.39 |
| waits for the rays in the longest 5 % of frames | not read again | 2.95 ms | **1.15** |

- **The card is still idle half of the time** (3.43 of 6.97 ms in a middle frame, 5.42 of 9.00 in the longest 2 %). In a middle
  frame: 1.25 ms while the queue waits for a job's commands, **1.26 while the queue translates and 0.74 while the recorder still
  writes**. The last two are our own code; how much of them is copying vertices (11.6 MB a frame, 56 % unchanged) is not known.
- **The physics step**: elf00 (hkpIntegrate) and elf01 (hkpCollide) run every 65.5 ms, over about two frames. The 21 % of frames in
  which they start hold 39 % of the long frames (51 % in the `KZ_ASIDE=1` run); p99 9.18 ms against 8.86 without.
- The number of rays hardly changes from frame to frame: no bursts of rays.

Both next steps of that evening are done: the run through a fight (above), and unchanged vertices kept ([[vertex-keep]]).

### `KZ_ASIDE=1`: the first change that makes the frames even (2026-12-23, run of 01:23)

[Data](../docs/data/aside-2026-12-23.txt). An upstream switch, no code of ours: skinning, particle vertices and light probes
(jm_gfx) go to workers 0 to 5, the particles' rays keep 6 to 11. **Measured** (user's run, same build, spot and view as the
run before it, 1637 / 1655 draws, 3.56 / 3.55 ms on the card):

| | default (2) | `KZ_ASIDE=1` |
|---|---|---|
| 1 % / 0.1 % low | 89.1 / 77.1 fps | **108.7 / 97.0** |
| from one frame to the next, p99 | 4.20 ms | **2.41** |
| spread of the frame times (sd) | 1.41 ms | **0.78** |
| main thread's waits for the rays, in the recorded frames | 1,017 | 481 |

- **Outside of what the runs differ by**: in seven earlier runs without it, no part of 1500 frames had a change from frame to
  frame (p99) under 3.79 ms; in this run they are 2.03 to 3.03. The best earlier lows at this view: 102.9 / 92.0.
- One run so far. The median frame is the same (6.95 / 6.96 ms): the gain is all in the long frames.
- Not free: 905 threads woken a frame (468), and a ray takes 13.6 us (10.7), probably as more workers share the eight cores.
- **What is left are long ray jobs**: main waits 2.95 ms for the rays in the longest 5 % of frames, 0.63 in the middle ones.

The long jobs are cut into pieces since (card [[ray-split]], above).
Estimate from this run's jobs: the longest tenth of the waits 6.9 ms, then about 3.7. If `KZ_ASIDE=1` holds, it is a candidate
for upstream: their default comes from when the post effects ran on the SPU workers.

### Why the rays are late: queued behind other work while half the workers are idle (2026-12-23, run of 01:18)

[Data](../docs/data/rays-2026-12-23.txt). **Measured:**
- **Every ray costs about the same (10 to 11 us); a long job is one with many rays**: 124 (p50) in jobs over 1 ms, 15 in the
  others; time against number of rays: correlation 0.97. 1,159 rays a frame. So the long jobs can be cut.
- **In the longest 15 % of the main thread's waits (p50 6.6 ms) every ray job starts after the wait began**, the last one 5.1 ms
  into it. Rays may run on the task workers (6 to 11) only: those are 4.9 of 6 busy, with skinning, particle vertices, light
  probes and engine tasks as well; **the SPU workers (0 to 5) are 1.1 of 6 busy**.
- Upstream put jm_havok and jm_gfx on the task workers so that they would not share six SPUs with this frame's post effects
  (`spurs.cpp`, cellSpursAddWorkload; `KZ_ASIDE`, default 2). **The post effects run on the card now** (the run's log).

**Estimated by replaying the recorded jobs** (unchanged, the replay gives the measured waits): p50 / p90 of the wait 1.6 / 6.3 ms
as it is; only cut at 32 rays: 0.2 / 5.4; six workers free for rays: 0.3 / 4.8; both: 0.0 / 3.6. The last two assume a job is
ready as soon as the particle update before it has ended: the most favourable case.

(Then: `KZ_ASIDE=1`, above.)

### The long frames wait for the physics ray casts (2026-12-23, runs of 00:36 to 00:41)

[Data](../docs/data/occ-2026-12-23.txt), `k2xlist.py`. **Measured**, the same in three runs (`KZ_OCCLUSION` 0, 1, 2):
- **The main thread stands and waits until the job list jm_havok is empty**: 4.83 / 3.73 / 4.17 ms in the longest 5 % of
  frames, 0.90 to 0.94 in the middle ones. That is all of what the long frames are longer (3.3 / 2.8 / 2.9 ms); it grows
  by 0.94 / 0.79 / 0.86 ms for each ms of frame.
- It waits by reading the list's counters again and again (622C0 -> 3CB818), so no recorded call shows it. Two places:
  4E07DC (every frame) and 508148 (only some frames, 3 to 5 ms). Both ask for list 6, jm_havok in the game's own table.
- Not chance: the list runs empty in the last 25 us of 54 to 59 % of the silent waits over 2 ms; at a random moment inside
  the same waits: 0 %. The other lists: 0 to 4 %, their chance level.
- jm_havok holds only **ray casts (wws04)**. In a wait over 1 ms: 18 to 21 of them, 6.4 to 8.3 worker-ms of work, and
  **the longest one alone takes 3.1 to 3.3 ms (p50), of a wait of 3.5 to 3.9**. 9 to 10 % of the ray casts take over 1 ms
  and hold 41 to 44 % of their time (p50 0.2, p99 3.2 ms).
- **They compute**: 99.2 % of 630,000 samples are in the game's own SPU code, 0.8 % in K2XPC and Windows.
- They come in bursts: mostly in frames one after another, then a pause of 55 to 65 ms. Not a fixed 30 Hz.

**Inferred** (~~so more workers would gain little~~: wrong for the longest waits, where the rays queue, see above): one long
ray cast sets the wait; making
the ray-cast program faster, or cutting its long jobs, would. The code behind the 5 ms jobs is not known yet: the player
build's game code has no symbols (the development build's has).

**Ruled out here:** pixel counts as what sets the frame: all three levels alike (card occlusion-old-counts).

**Pitfall:** `KZ_MAIN_STACKS` starts its clock only where the main thread waits for all jobs; a frame in which it waits at
508148 instead is joined to the next (rounds of 33 ms that no frame has). Cut the samples elsewhere before comparing.

### After the A/B of wake-few (2026-12-23)

- **The wake-ups were not the cause** (card wake-few): four fifths fewer, frames and elf08 as before. What the section below
  says of their cost is **withdrawn**; that elf08 ends the long rounds of that run stands, not why it takes longer.
- At this view (1,660 draws, p99 9.8 ms) the longest 10 % of rounds are 2.1 ms longer than the middle ones: 0.8 ms in the main
  thread's own part, 1.4 in part 3, where **ray casts (wws04)** hold up most (+0.43), then elf08 (+0.27). A ray cast job takes
  0.18 ms (p50), but 2.5 to 2.9 at p99.
- **The main thread's own part** (p50 2.6, p99 4.4 ms): same number of jobs added (97) in long and middle ones, but it stands
  still between two of them for 0.88 instead of 0.34 ms, in none of the recorded calls (15 us and more): it computes, or it
  waits by looking at memory. Ray casts take more of the workers' time then (5.0 against 2.5 ms). Not known: what it does there.
- Answered above: the main thread waits for the ray casts in that gap.

### Why the jobs run long: one program, and the bells it rings (2026-12-22, run of 23:45)

[Data](../docs/data/jobs-2026-12-22-234514.txt): 1,373 rounds with every job recorded; recording did not change the frame
times (p50 7.23 with, 7.28 ms without). **Measured:**
- **elf08 (GeometryRenderingSPU, the draw lists of the geometry pass) holds up the long rounds**: +1.0 to 1.2 ms of the
  2.0 to 2.2 ms by which the longest 10 % exceed the middle ones. It runs once a round on one worker; in part 3 it is
  often the only job running (1.05 ms alone, 0.33 in the middle). 2.35 ms in middle rounds, 3.83 in long ones.
- **Not for more draws**: 2,127 a frame at its middle runs, 2,104 at its long ones (steady view).
- **It wakes sleeping workers, again and again**: it adds small jobs (skinning, light probes of 4 us) to jm_gfx one by one.
  The workers empty the list as fast as it fills it, so the ready count goes from 0 to 1 each time (every one of 159,204
  times), and each time `spurs_line_stored` rings for all of them: `more = in.nspus`, WakeByAddress on elf08's own thread.
  Middle runs: 16 threads woken; long ones: 390. Fit over 3,072 runs: 315 us for each 256 KB block it fills (its real
  work) + **2.75 us for each thread woken**; the blocks explain 59 % of its variation, with the wakes 77 %. The wakes cost
  it 0.77 of 3.75 ms in long runs, 0.02 of 2.27 in middle ones.
- **It also loses its processor**: 0.25 to 0.58 ms in long runs, about 0 in middle ones, and shares its core more (the other
  half busy 18 to 37 % of the time, 1 to 9 % in the middle).
- Nothing it waits for: 0 % asleep or spinning on a line. Workers wake in 6 us (p50), 14 (p90).
- Correction to the list below: part 1 is the main thread's own work, but the workers are busy beside it (skinning,
  particles, kd-tree); "alone" is wrong.

**Inferred:** when ray casts keep the task workers busy, the list stays filled and nobody has to be woken; when they are
idle, each added job wakes them all. That decides from frame to frame whether elf08 takes 2.4 or 3.8 ms.

**Uploads, measured** (1,423 frames hashed): 11.6 MB of vertices a frame; **56 % of the bytes are unchanged since they were
last sent; 4.2 MB (36 %) go more than once in the same frame; 5.2 MB are really new**. 35Axxxxx and 34Dxxxxx: 100 %
unchanged; 204 to 20Fxxxxx: about 40 to 55 %.
**Occlusion, measured:** 101 pixel counts a frame read back; **conditional drawing stops the card about 8 times a frame**
until a count is there (`vkCmdCopyQueryPoolResults` with WAIT, `conditional`). What that costs is not measured.

**Proposed**, each behind a switch: (1) **built** 2026-12-22 at the user's yes: [wake-few](../changes/spurs/wake-few.md)
(`KZ_WAKE_FEW=1`, branch `feature/wake-few`, player package of 23:58): one worker woken for a job added, none while one is
looking; next the A/B at one spot (`-Tag wake-off`, then `-Tag wake-few -Set "KZ_WAKE_FEW=1"`); (2) vertex ranges sent already in the frame used again, then unchanged
ones kept in video memory; (3) the 8 stops timed, then avoided with counts of an earlier frame ([[occlusion-query-latency]]).

### Found (2026-12-22, run of 23:22): the card waits for the engine's own round

[Data](../docs/data/waits-2026-12-22-232222.txt); 7,373 frames in the level; p99 11.42 ms (87.6 fps), p99.9 13.02 (76.8),
frame-to-frame change p50 1.10, p99 4.83 ms. **Measured:**
- **Long frames are the card standing idle.** Its work is the same (4.32 ms in the slowest 2 %, 4.30 in the middle); its
  idle time grows 1.01 ms for each ms a frame is longer (7.3 against 3.7 ms).
- **It is idle because the queue has no commands**: the queue's wait for an SPU job is 4.0 ms in the slowest frames,
  1.0 in the middle, and grows 0.72 ms per ms. One place, once a frame: IO xxxx60DC, the commands of the second drawing
  pass (upstream's RENDERER.md, "the job at C4DC").
- **The round behind it is serial**: (1) the main thread alone, from seeing all jobs done to starting the next frame's
  and arriving at its wait, 2.71 ms; (2) jobs until the second pass's commands are written, 3.00; (3) jobs until all are
  done, 2.16; together 7.87, the frame's p50 is 8.0. The round's spread comes from part 3 (0.90 ms per ms; sd 0.81),
  then part 1 (0.21; sd 0.37). SPU job runs per ms are about the same in short and long frames (215, 241, 251).
- **Nothing in the round waits for the card**: K2XPC never waited for it (0.00 ms), no game thread touched a page it
  owns, no surface was read back. The main thread's 1.7 ms wait for the end-of-frame label overlaps parts 2 and 3: a
  longer one does not delay the jobs (+0.06 ms per ms). SPU programs look at the block label E0010480 12 times a frame,
  also while it is held back, but never twice in a row: none waits for it. Pixel counts: 146 a frame, 1.2 KB, on their way
  about 1 ms; the main thread waited 0.17 ms for them in the slowest frames.
- **Transfers do not grow in long frames**: vertices 11.7 MB, all of it from main memory (the mirror takes nothing in the
  level), indices 3.2, constants 1.1, textures 0.14 MB a frame, the same in both.
- The log in memory (first run with it) did not change the swings.

**Withdrawn** by this run: that block labels held behind pixel counts stall the engine (`KZ_EARLY_BLOCKS`), and that main
thread and queue take turns at the end-of-frame label (looked so at first: the wait ends 16 us after the label).

**Not known**: which jobs make part 3 long, and how much of parts 2 and 3 is jobs running, waiting for each other, or
workers waking up. KZ_WAITS has no single jobs yet. At other places in the game the picture may differ: one spot, one run.

### Where the CPU and the card wait for each other: the list (2026-12-22)

The path (the user, 2026-12-22): "We were looking into waits, readbacks/transfers, pipe drains, etc. and those are the
right path. We already established the GPU isn't setting the pace." Numbers: the runs of 21:43 and 22:50-22:58.

| Wait | Known | Not known yet |
|---|---|---|
| Labels held behind pixel counts (22 a frame) | about 1 ms each (p50 0.96, p90 1.31) | which threads wait for them; whether `KZ_EARLY_BLOCKS` ever released one (untested, not ruled out) |
| Pixel counts read back every batch (small downloads) | main thread 0.07-0.33 ms in the slowest frames | how long each is on its way |
| The queue waiting for an SPU job's commands | 2.6 ms in slow frames, 1.9 in typical ones: it grows | which job, and what that job waits for |
| A batch: submit to noticed | 0.67 ms for 0.06 ms of work (p50), 23 batches a frame | how much is queueing, the card, or noticing late |
| Index and constant data read over PCIe while drawing | about 80 % of the card's PCIe reads; `KZ_RING_VRAM`: no proven gain | |
| Vertex data copied before each batch's draws, and a barrier | `KZ_VERTEX_VRAM`: 15-20 % less card time, same frame times | how much of it is unchanged (`KZ_WAITS_HASH=1`) |
| Barriers inside a batch | the card busy without a shader running: about 0.8 ms a frame | their number and kind |
| Game threads stopped on a page the card owns | 0 faults in the level | |
| Our own logging | a log line 242 us, KZ_FRAMES a write at every flip: gone since log-memory | |

**Built for the rest:** [wait-audit](../changes/tooling/wait-audit.md) (`KZ_WAITS`) and
[log-memory](../changes/runtime/log-memory.md), branch `feature/wait-audit`, in the player package of 23:16; run by
the user at 23:22 (Found, above).

    powershell -NoProfile -ExecutionPolicy Bypass -File "$env:USERPROFILE\Killzone II PC\kb\tools\capture\profile-session.ps1" -Tag waits -NoNsys

**Judged by lows and frame-to-frame stability only**, never by averages (the user, 2026-12-22: "the frame-rate swung wildly in my first tests. Some frames were 6ms, some more like 18ms, the average, especially in these early stages, is deceptive. We want to look at .1% lows, and general frame stability, not averages.")

**The run of 2026-12-22 21:43** (`profile-session.ps1`, the player build with frame-transfers, code `38843be`, the same
settings and spot as above; every number below: [run-2026-12-22-214341.txt](../docs/data/run-2026-12-22-214341.txt),
read with `kb/tools/k2xframes.py` and `kb/tools/k2xtimeline.py`). Measured:
- **Disturbed frames, by their timing.** The timeline's printing (300 frames, about a million events, 68 MB into the
  log): frames 10269-10911, about 12 s at about 19 ms a frame. Nsight's capture (21:44:50.7-57.6) fell mostly into
  those frames. Nsight's save ran beside the game until it closed (`nsys stop` returned at 21:46:39, about 100 s).
  Clean: the level before F7 (frames 9080-10260, 9 s, only the in-memory `KZ_FRAMES` / `KZ_TRANSFERS`) and the
  timeline's own 236 frames (table frames 10028-10263).
- **Lows and stability, level before F7:** p50 7.47 ms, p99 11.41, p99.9 13.67, longest 17.47; 1 % low 87.7 fps,
  0.1 % low 73.1 (the mean of the slowest 0.1 %: 57.2); frame-to-frame change median 0.97 ms, p90 2.67, p99 4.54;
  67 frames a minute 1.5x over the median of the 61 around them. After the print (frames 10950-18200, Nsight saving):
  p99 11.85, p99.9 13.87, longest 16.22; 1 % 84.4, 0.1 % 72.1 fps; frame-to-frame change median 1.15, p99 5.00 ms.
- **The slowest frames against the middle ones did the same work** (transfer table; the slowest 1 % after the print,
  the slowest 5 % of the timeline frames): draws, batches, GPU time (4.20 vs 4.18 ms; 3.91 vs 3.92), vertex, index and
  constant bytes (ratios 0.99-1.04). In all of them: no waits for the GPU, no readbacks, no pipeline stalls, no
  `pre_waits`; mirror pages about 0 (9 KB in the timeline's slow frames). What grew: the queue thread's `draw()` (5.84
  vs 3.91 ms in the timeline frames, 4.04 vs 3.75 after the print), texture bytes (254 vs 138 KB), pixel-count waits
  (0.07-0.33 ms, about 0 in the middle).
- **The timeline's slow frames** (12 of 236, 11.3-13.7 ms against 8.5): SPU job time over all workers 73.9 vs 50.4 ms
  a frame (+47 %); the busiest worker 10.3 vs 7.8 ms, most of the frame; workers 6-11 55.3 vs 39.3 ms; the main
  thread's waits 5.9 vs 4.0 ms, mostly in the call returning to 048B18 (3.3 vs 1.4). Programs that grew most: wws23,
  wws02, elf04, wws04. The game asks for 6 SPUs (log: `spu_initialize: 6 SPUs`); the PC: 7800X3D, 8 cores, 16 threads.
- **Written for the GPU through host memory, in the level:** vertex staging 1.17 GB/s (10.2 MB a frame, copied to VRAM
  per batch), the ring 0.48 GB/s (index 2.9 MB and constants 1.1 MB a frame, read by the GPU from host memory),
  textures 15 MB/s, mirror pages about 0, readbacks 0. The same in slow and typical frames.

**Inferred from it** (not verified; partly withdrawn the same day, below): the slow frames are not made by transfers, readbacks, GPU waits or more GPU work:
the GPU did the same 4 ms in them. Their CPU side took longer: the SPU jobs above all (the busiest worker busy for
most of the frame), with the queue thread's `draw()` and the main thread's waits growing too. That is the user's first
hypothesis ("the CPU cannot feed or fast enough"), narrowed to the SPU job workers, at this spot, in this run. The
host-to-GPU traffic is about 7 % of a PCIe 4.0 x16 link's ~25 GB/s and does not grow in slow frames. Not settled by
this run: the 10 MB a frame of vertex data copied again for every draw as a steady cost (memcpy on the chore threads,
which share the cores with the SPU workers), and how much of it is byte-identical (not counted). MediEvil's memory work
and what of it maps here: [study-medievil-performance](../docs/study-medievil-performance.md), part 3.

**Next, proposed** (each one launch with the user's go, or a code change after a yes):
1. Per-thread CPU time in the slow frames, without the timeline: Nsight Systems (CPU samples, context switches), the
   game quit right after the second F7: which SPU worker threads run, on which cores, whether they wait for a core
   (an SMT sibling, the chore threads, other processes). `profile-session.ps1 -Tag cpu-threads` (the timeline is off
   by default now).
2. Where the 10 MB a frame of vertex data comes from (code): `vertex_bytes` split by reason (main memory; local memory
   whose pages are hot; local memory changed within the batch) and the byte-identical share (a hash per source range
   against the previous copy, MediEvil's upload-hash audit). If much of it is identical: reuse within a frame
   (MediEvil's ring reuse: 17.8 to 4.0 MB a frame) or a VRAM copy kept until the range changes (MediEvil's S2).
3. The same spot on the development build (no PGO, not x86-64-v3): MediEvil found those builds spikier.
4. The 21:43 Nsight capture is kept (`<captures>\nsys\gpu-half-busy-20261222-214341-1.nsys-rep`, 91 MB) but holds
   mostly the disturbed frames: read after all, below.

**The user on that reading** (2026-12-22): "the threads being "busy" just means it's waiting on something, or hasn't finished it's assigned work, it says nothing of what it's actually doing. It could easily be waiting on a write from the GPU." "The data transfered there isn't insignificant, I believe at my link speed under ideal conditions that's .7-1mS, however, of the GPU or CPU are waiting on that data, you could end up with those transfers taking up multiple mS of the frametime." "The GPU reading Index and constant data over PCI-E is another big candidate. The render pipeline could be draining." "I expect the Nsight capture of the GPU will show lots of spikes, context switching, and uneven work where the GPU isn't actually saturated. My testing backs it up too, when you look in an area that doesn't have a lot of smoke/full screen effects, the GPU usage can get close to 100%." "The PS3, especially this game and others that leveraged the cell processor often unloaded work the GPU would normally do onto the cells cores. But on the PC, the penalty for moving that data around is HUGE."

**Checked against the code and the data after that** (2026-12-22):
- **SPU job times are wall time** [code: `spurs.cpp`, a job's time is `gcm_time_ns()` around `spu_run`, a task's around
  `SwitchToFiber`]: they include every wait inside the job (spinning on memory another side writes, the OS taking the
  core away). The reading "the SPU jobs took longer, so their work sets the pace" is **withdrawn**: they ran longer,
  for a reason not yet known, and waiting is as possible as working.
- **The CPU side does wait for GPU writes, about 1 ms each time** (timeline, 236 frames): the label at the start of
  each 256 KB block of frame memory (E0010480, 22 a frame; the engine gets a block back when it is stored,
  docs\STATUS.md "opcode 35") is held from the moment the queue reaches it until the pixel counts before it have come
  back from the GPU: p50 0.96 ms, p90 1.31 ms [code: `state.cpp`, `release` / `deliver`; only the end-of-frame label
  E00104B0 is released early, `early_label`]. A batch takes 0.06 ms of GPU time (p50; p90 0.50) but 0.67 ms from submit
  to the queue seeing it done (p90 0.98). The holds are the same in slow and typical frames (21 ms of hold summed over a
  frame in both). Which threads wait on those labels, and for how long, is not measured.
- **Nsight capture 1** (GPU metrics every 50 us; its 379 frames all fall inside the timeline's printing, so the CPU side
  was disturbed, the GPU's own work per frame not): per frame (p50) GPU busy 6.9 ms, of it drawing 5.3, **copies 0.6**
  (they run as compute on the graphics engine; the copy engines stay idle), **the graphics engine busy with no shader
  running 0.8** (barriers, waits for idle, command fetch, context switches); the GPU **read about 20 MB a frame over
  PCIe** (p10 19.4, p90 21.0; from the RX share at 32 GB/s, an estimate), **about 80 % of it while drawing** (827 MB/s
  against 198 MB/s during the copies): index and constant data read from host memory during the draws. 448 idle gaps a
  second (p50 400 us).
- **A second GPU context in K2XPC.exe** (context 16659): switched in twice a frame (742 slices in 7.1 s, p50 147 us),
  and every switch leaves the GPU idle about 100 us (from one context's save to the next one's restore: p50 98.4, p90
  102.4 us). K2XPC itself makes one device with one queue [code: `vk.cpp`, `vkCreateDevice` once, `vkGetDeviceQueue`
  once], so the context is the driver's or an injected tool's [inferred: the NVIDIA overlay, or the driver's DXGI
  present layer for Vulkan]. Not seen in the capture's first 8 frames, then in every frame.
- **The rings are in system memory**: `buffer_create(..., host = true)` takes the first HOST_VISIBLE | HOST_COHERENT
  type [code, `vk.cpp` `mem_take`]; vulkaninfo on this PC (driver 616.92, 2026-12-22): type 2 is HOST_VISIBLE |
  HOST_COHERENT on heap 1 (system memory), type 4 DEVICE_LOCAL | HOST_VISIBLE | HOST_COHERENT on heap 0 (VRAM: ReBAR is
  on). So the index and constant ring and the vertex staging are system memory; Nsight's BAR1 write requests are near
  0 (p90 0) as that predicts.
- The bandwidth share ("about 7 % of a PCIe 4.0 x16 link") is **withdrawn** as an argument: it averages over the frame,
  while a transfer that the GPU or the CPU waits for costs its whole latency on that frame's path (the user, above).

**Proposed next** (code behind switches, off by default, one per launch; the user decides):
1. `KZ_RING_VRAM=1`: the index and constant ring in DEVICE_LOCAL | HOST_VISIBLE memory (ReBAR): the CPU writes cross
   PCIe as it writes them; the draws read VRAM. Judged by lows, frame-to-frame change, and Nsight's RX while drawing.
2. `KZ_VERTEX_VRAM=1`: the vertex ring the same way, so no copy at the start of each batch and no transfer-to-vertex
   barrier (MediEvil's U2 idea; the ring is already fenced per batch).
3. `KZ_EARLY_BLOCKS=1`: the block labels (E0010480) released when the queue reaches them, like the end-of-frame label,
   not behind pixel counts. Risk: the "opcode 35" class (a program in a returned block); the kept program copies cover
   it, and their counters show it.
4. One launch with the NVIDIA overlay off, to see whether the second GPU context goes (a setting of the user's).

**The user on those** (2026-12-22): "The overlay is the least critical, and as with MediEvil, it's only when it's open.
It's the kind of thing to look into in the final stretch, but it's not a systemic issue with the architecture." and
"you can build the expirament(s) on a new branch." **Built** 2026-12-22 on `feature/gpu-data-paths` (from
`feature/frame-transfers`), each behind its own switch, off by default: [ring-vram](../changes/renderer/ring-vram.md)
(`KZ_RING_VRAM`), [vertex-vram](../changes/renderer/vertex-vram.md) (`KZ_VERTEX_VRAM`),
[early-block-labels](../changes/renderer/early-block-labels.md) (`KZ_EARLY_BLOCKS`). rsx_tests scenes: 292 checks,
0 failures, 0 validation errors with each memory switch and both (memory type 4, the 24,138 MB heap). In the player
package since 22:31. `profile-session.ps1 -Set "KZ_...=1"` passes a switch to the game (and to the administrator
window). The overlay: left for the end.

**The A/B, one change per launch** (proposed; the user's go for each): the same spot and view, about 60 s, quit
normally; `-NoNsys` (no profiler: lows are judged without one), the transfer table records every frame. Base, then each
switch alone; whatever helps, then with Nsight to see the mechanism:

    powershell -NoProfile -ExecutionPolicy Bypass -File "$env:USERPROFILE\Killzone II PC\kb\tools\capture\profile-session.ps1" -Tag ab-base -NoNsys
    ... -Tag ab-ring -NoNsys -Set "KZ_RING_VRAM=1"
    ... -Tag ab-vertex -NoNsys -Set "KZ_VERTEX_VRAM=1"
    ... -Tag ab-blocks -NoNsys -Set "KZ_EARLY_BLOCKS=1"

### Before the run (2026-12-22)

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
the swings between frames are not in them. (2026-12-22: this paragraph reasons from averages; the per-frame data of
the 21:43 run above replaces it.)

**MediEvil's methods** for the same symptoms (read 2026-12-22 by two agents): [study-medievil-performance](../docs/study-medievil-performance.md).
Its first candidates for K2XPC [inferred]: CPU/GPU lockstep through the occlusion spin (**withdrawn 2026-12-22**: it
rested on a sum of averages, 4.1 ms GPU + 3.2 ms `draw()` against an 8.7 ms frame, which says nothing about frames that
swing between 6 and 18 ms (the user, 2026-12-22: "the frame-rate swung wildly in my first tests. Some frames were 6ms, some more like 18ms, the average, especially in these early stages, is deceptive. We want to look at .1% lows, and general frame stability, not averages."); per frame, the 21:43 run found pixel-count waits of
0.07-0.33 ms in the slowest frames); GPU idle at the frame boundary (whole-frame submission, the
frames-ahead bound); timed guest waits rounding up to whole milliseconds; SMT sibling and interrupt-core contention;
runtime sync overhead on the PPU main thread. Also: MediEvil found PGO and x86-64-v3 builds spikier, and the player
build is both (a same-spot A/B against the development build would show it here).

The step that was next then (run by the user at 21:43, above), in PowerShell (it now also writes the transfer table):

    powershell -NoProfile -ExecutionPolicy Bypass -File "$env:USERPROFILE\Killzone II PC\kb\tools\capture\profile-session.ps1" -Tag gpu-half-busy

(`-DryRun` added at the end prints what it would start; checked 2026-12-22 for both builds). On the player build. At the spot, F7 starts an Nsight Systems capture (GPU metrics at 20 kHz: graphics and SM busy,
PCIe throughput [to confirm in the capture]; CPU context switches and samples of the game's threads) and the runtime's
own timeline of the next 300 frames (`KZ_TIMELINE`: what the main thread, the SPU jobs and the queue waited for; off by
default since the run: its printing slowed the 12 s after it); F7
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

- 2026-12-22, run of 21:43, per frame (the slowest 1 % and 5 % against the middle ones), at that spot: waits for the
  GPU, readbacks, pipeline stalls and `pre_waits` (0 in all of them); more data written for the GPU, more GPU work (the
  same in slow and typical frames). The mirror: about 0 bytes a frame in the level.
- 2026-12-22, withdrawn: the sum of averages (4.1 ms GPU + 3.2 ms `draw()` ~ 7.3 of 8.7 ms) as evidence of CPU/GPU
  lockstep (the user, 2026-12-22: "the frame-rate swung wildly in my first tests. Some frames were 6ms, some more like 18ms, the average, especially in these early stages, is deceptive. We want to look at .1% lows, and general frame stability, not averages.").
- 2026-12-22, for the averages: readbacks and the GPU waits the runtime counts (0.00 a frame in the level), pipeline
  creation (0 stalls). Not ruled out for single frames: the counters are 600-frame totals.

## Evidence

- 2026-12-22 21:43: [run-2026-12-22-214341.txt](../docs/data/run-2026-12-22-214341.txt) (the transfer table and the
  timeline, read per frame; the raw files stay in `<captures>`: transfers, frames, nsys, and the game's log).
- 2026-12-22: the user's numbers, quoted above.
- 2026-12-22, read in the code: the counters and the 600-frame log line (`state.cpp`, the `gpu: flip` line), `KZ_SLOW`
  (same file), the exit report `backend_report`.

## Timeline

- 2026-12-22: opened from the user's first in-level run.
- 2026-12-22: that run's counters read (no waits, no readbacks, GPU about 4.1 ms a frame); `profile-session.ps1`
  written (not run); a per-frame transfer table proposed.
- 2026-12-22: the user's go; the table built (card frame-transfers), the player build made with it; the user's concern
  about the mirror recorded with what the code does (re-uploads changed pages only; `pre_waits` barriers).
- 2026-12-22 21:43: the user's profiling run. Read per frame: lows and stability, the slowest frames against the middle
  ones, the timeline frame by frame and joined with the table (`k2xtimeline.py`, new). Found: the slow frames carry the
  same GPU work and the same transfers; their SPU jobs take longer. Found too: the timeline's printing and Nsight's save
  disturb the frames after them (`profile-session.ps1`: the timeline off by default). The averages reasoning withdrawn
  (the user's words, above); MediEvil's memory work read in depth (study, part 3).
- 2026-12-22: the user's corrections (SPU "busy" is wall time; transfers cost their latency, not their share of the
  link; index and constants over PCIe; the Cell's work moved onto the CPU side). Checked: job times are wall time; the
  block labels are held ~1 ms behind pixel counts; Nsight capture 1 read (`k2xnsys.py`, new): 20 MB a frame read over
  PCIe, mostly while drawing, copies 0.6 ms a frame as compute, a second GPU context twice a frame. Proposed: rings in
  ReBAR VRAM, early block labels, a launch without the overlay.
- 2026-12-22: the overlay left for the end (the user). The three experiments built on `feature/gpu-data-paths` (cards
  ring-vram, vertex-vram, early-block-labels); rsx_tests pass with them; in the player package. `profile-session.ps1`
  takes `-Set`.
- 2026-12-22: before the A/B, at the user's request ("do that before I run these"): the game code no longer has to be
  built again after each new package (card game-stamp-pycache, branch `fix/game-stamp-pycache`, merged into
  `feature/gpu-data-paths`); the game code built once with the new stamp; the player package of 22:46 has the fix and
  the three experiments.
- 2026-12-22 22:50-22:58: **the A/B run by the user**, one launch each: "it's hard to tell if they made much of a
  difference ... None of them cleared up the very very large swings, the GPU is still starved." Level only
  ([data](../docs/data/ab-2026-12-22-data-paths.txt)), p99 / p99.9 frame, frame-to-frame change p50 / p99: base 11.64 / 13.08, 1.12 / 5.06;
  ring 10.95 / 12.90, 1.13 / 4.73; vertex 11.61 / 13.28, 1.22 / 5.18; blocks 11.50 / 12.94, 1.28 / 5.27 ms. Within a run
  the p99 of 10 s stretches moves by 0.5-1.3 ms, so none is a proven gain; one run each, and the base's view changed
  more (autocorrelation +0.3 against about -0.2 in the others). **GPU time per frame (p50) fell with KZ_VERTEX_VRAM:
  3.62 ms against 4.24-4.53**, and the frame did not get shorter: the GPU does not set the pace here. Early blocks: the
  switch was on (log), but whether it ever fired is not known (its count is in `backend_report`, not printed at a
  normal quit).
- 2026-12-22, the shape of the swings: a long frame tends to be followed by a short one (lag-1 autocorrelation -0.15
  to -0.25 in the three steady runs), and there is a weak 8-frame rhythm (+0.13 to +0.21): a steady rate, delivered
  unevenly. Frame time follows `draw_ms` (+0.37 to +0.44), not GPU time (about 0).
- 2026-12-22, scheduling in Nsight capture 1 (disturbed frames): the 12 SPU workers go to sleep and wake about 8,600
  times a second each, on all 16 logical processors. [code] the engine's main thread waits each frame for all SPU
  jobs (`game_sleep`, return address 0627CC). [inferred, next to measure] wake-up latency along that job chain. Upstream
  found longer spinning (`KZ_SPINS`) and thread placement slower (docs/SPURS.md, STATUS.md): do not repeat blindly.
- The 21:43 timeline log is gone (the game keeps five logs); its results are in the data file of that run.
- 2026-12-22: wait-audit and log-memory built at the user's request; the waits known so far gathered in one list (top).
- 2026-12-22 23:22: the user's run with wait-audit, read (`k2xwaits.py`, `k2xround.py`): see Found, top.
- 2026-12-22 23:45: the user's run with single jobs, read (`k2xjobs.py`): elf08 and its wake-ups; vertices sent again;
  the card's stops for conditional drawing.
- 2026-12-22: wake-few built; the SPURS suite run with the user's go (0 failed, 19 runs).
- 2026-12-23: wake-few hung the game (the user); found and fixed (card); the baseline run `wake-off-20261222-235957` is kept.
- 2026-12-23: A/B of wake-few (the user): no gain; its reason withdrawn; the main thread's part and the ray casts next.
- 2026-12-23 01:23: the user's run with `KZ_ASIDE=1`: 0.1 % low 77 to 97 fps, frame-to-frame p99 4.2 to 2.4 ms. Ray jobs cut
  into pieces: built (ray-split).
- 2026-12-23, evening: what elf09 waits for, found: a list the first elf13 wrote.
- 2026-12-23, evening: 1.0.9 taken into `work`; `tools/k2xauto.py` runs the game by itself (the user's go, PC free); first repeated comparisons, above.
- 2026-12-23 17:37: the user's run with KZ_WAITS_TOUCH, read above.
- 2026-12-23: the user on our branches: "It seems like we're making new branches for every code change, I just want to look into the sustainability of
  that." Proposed: what helps goes into `main`, experiments that brought nothing are taken out (their cards stay), one short branch at a time from
  `main`, and upstream's 1.0.8 and 1.0.9 taken in then (a trial merge: conflicts in state.cpp and tests/rsx/test.cpp only).
- 2026-12-23 16:20: the user's runs with RTSS at 120 and the tick's samples: even frames at 120; the measuring point corrected.
- 2026-12-23: the chain of a frame read, task by task; three proposals.
- 2026-12-23: the user on MediEvil's CPU one frame ahead; measured here: not so.
- 2026-12-23 02:35: the user's three light runs; the 15 Hz tick named, the two states of the main thread found.
- 2026-12-23 02:08: the user's run through a fight; the 15 Hz spikes read. `KZ_VERTEX_KEEP` built.
- 2026-12-23 02:02: the user's run of `KZ_ASIDE=1,KZ_RAY_SPLIT=32`: held; read above. SPURS suite with it: 0 failed.
- 2026-12-23 01:56: the user's run with the copy crashed as well; cause found (ray-split: the cut job's number of rays was written
  into the next job's parameters) and corrected.
- 2026-12-23 01:37: the user's run with `KZ_RAY_SPLIT=32` crashed after about 3 s in the level (ray-split: a piece had a garbage ray).
  Pieces now read a copy of the rays, and stores that are not theirs are refused.
- 2026-12-23 01:19: `KZ_PARTICLE_RAYS=0` crashed a second into the level (card particle-rays); the run before it (rays per job)
  read: late rays, idle workers.
- 2026-12-23 00:36: the user's runs of `KZ_OCCLUSION` 0, 1, 2 and the stacks: "I believe 1/2 was better, but assuming the
  patches were working, it's not the limiting factor". Read: the long frames wait for the physics ray casts.
- 2026-12-23: next: `profile-session.ps1 -Dev -NoNsys -Stacks wws04` (the development build names its SPU functions; its `userdata`
  got a copy of the save and settings; the script now fetches that build's samples too, not run yet).
- 2027-01-02: closed, in a review of all notes.
