---
id: gpu-starved
kind: issue
title: "The card is a third idle and the 0.1 % lows are far below the average: what starves it, piece by piece"
state: done
priority: high
opened: 2026-12-25
updated: 2027-01-02
cards:
  - "[[wait-audit]]"
  - "[[program-table]]"
  - "[[sets-spread]]"
  - "[[visible-native]]"
  - "[[list-transfers]]"
  - "[[main-core]]"
  - "[[textures-stay]]"
  - "[[list-halves]]"
  - "[[particles-before]]"
issues:
  - "[[drawing-thread]]"
  - "[[main-thread-waits]]"
  - "[[even-pace]]"
  - "[[hidden-objects]]"
docs:
  - data/gpu-starved-2026-12-25.txt
  - data/visible-2026-12-25.txt
  - data/work-1.1.0-2026-12-25.txt
---
## Now (2027-01-02): done

What starved the card on this PC is done piece by piece: the lists below, and after them skinning on the card, draws that change nothing and the native SPU programs. 0.2.0 holds the cap of 237 in all six test scenes ([release 0.2.0](../docs/data/release-0.2.0-2027-01-01.txt), part 2).
What follows it: [[gpu-underused]] (busy, but not filled), and on the Steam Deck [[deck-battle]], where the processor is the limit.

## Before (2026-12-25)

**2026-12-26: the drawing thread is the limit while the camera moves** ([data](../docs/data/drawing-thread-2026-12-26.txt)). All of the longest 1 % of the frames have some 2,750 draws; there it is idle for 0.01 to 0.13 of 5.6 ms, 3.8 of them inside draw()
(1.4 us a draw), the card 3.7. Standing: the logic tick on the main thread. **The geometry program (elf08) is off the critical path** (0.1 to 0.3 ms) since its parts always run side by side, and its time is spread over 26 functions: not worth writing anew now.
Plain upstream against all of ours: [data](../docs/data/result-2026-12-26.txt), [PERFORMANCE.md](../docs/PERFORMANCE.md). **Proposed, not begun:** draw() cheaper, or on two threads.

**Evening** ([data](../docs/data/particles-half-2026-12-25.txt)): [[particles-half]] takes another 26 % off the SPU work, and the geometry pass is no longer left in one part ([[list-halves]]). Second level 1 % low before the limiter: standing 176 to 199,
swinging 173 to 179, shooting 168 to 174 fps; on six cores 118 to 157 and 131 to 153. The largest items now: elf08 4.3, wws02 2.5, wws23 2.5, wws04 1.9 of 20 worker-ms.

**Afternoon, second level** ([data](../docs/data/second-level-2026-12-25.txt)). The wall view is at the limiter with [[hzb]]; the second level is now the harder one. There [[task-slots]] and [[sound-rays]] took 18 % off the SPU work and made the picture
at the monitor evener, but the raw lows stayed. What is left, still view: long frames are the main thread's logic tick (2.8 to 3.0 ms on the critical path, 1.7 to 1.9 in middle frames). Swinging: the chain elf13, elf08, elf07, elf06.
**Largest item of SPU work: particles** ([data](../docs/data/particles-2026-12-25.txt)): wws01, 02, 03 and their rays (wws04), 16 of 31 worker-ms a frame (wws05, counted with them here before, is the light probes). [[particle-vertex]] and [[spu-clear]]
took 44 % off wws01. What is left, and what could be done: [spu-work-on-the-gpu](spu-work-on-the-gpu.md), "Particles".

The user: "the GPU still isn't fully utilized, and the delta between .1% lows is still fairly large. I probably should have pushed back on the frame pacing change, because it's kind of "covering up" the underlying frame
to frame variance." So: no work on latency or pacing for now; raw frames only, always with the 0.1 % low and the longest frame.

Place: second level, right after loading, view still / swinging from side to side; `work` 0da1a2f with all switches. [Data](../docs/data/gpu-starved-2026-12-25.txt).

**1. Is the pipeline drained?** Yes, by the processor being late, not by the card being waited for. Of 4.59 / 4.36 ms the card is idle 1.61 / 1.92. Still: the recorder is writing the batch 45 %, the queue is drawing it 24 %,
handed over but not begun 15 %, waiting for commands 11 %. Swinging: 54 % is the recorder busy or held in the present by the limit of 237. The processor never waits for the card.

**2. What is late, and what takes exceptionally long?** The critical path (ms a frame, still, middle frames): `elf08` geometry lists 1.72, main thread 1.34, `elf13` visibility 1.24. Swinging, the longest tenth of the frames against
the middle ones: `elf08` +1.65, `elf13` +1.36, everything else together under +0.3. These two are nearly all of the variation in motion.
Two faults of the port on the drawing thread (**both corrected the same day**, [[program-table]] and [[sets-spread]]: longest frame 20.1 to 8.3 ms; upstream 1.1.0 has them):
- **The one frame of 18 to 24 ms in every minute**: `program_at` (`seen`) and `fprog_get` (`kept`), pipeline.cpp, are maps by memory address. The engine writes its programs to new addresses all the time, so they only grow; at
  131,073 entries both doubled in the same draw, 7.60 + 9.89 ms (that draw: 17.52 ms). Each doubling takes twice as long as the last, so the next would be some 35 ms [inferred]. Every draw looks both up: "programs" is 0.44 of
  2.5 ms a frame of draw().
- **1.0 to 1.2 ms about once a second in motion**: `texture_set` looks through all 16,384 sets when none is left to give out. Upstream does it from 4,096 sets on: shorter and more often ([[textures-stay]] changed that).

**3. SPU programs worth rewriting?** `elf13`: 53 % of its time is one function, `f_08fd0`, boxes against the planes of a view, one at a time: made for AVX. `elf08`: flat, no function over 5 %. Neither belongs on the card: the
processor needs the result at once to write the commands, a round trip in every frame. Particle vertices and skinning could go there, but they are not on the critical path (`k2xpath.py`): no shorter frames.

**What `elf13` is** (the user, 2026-12-25: "is the "visibility" portion purely for occlusion queries?"): no. It is the engine's PortalZonesSPU: which objects lie in the camera's view, seen through the portals between zones, and which level of
detail each gets; then again for the shadow maps. It also leaves out what lies wholly inside a hidden volume, which is occlusion culling by geometry (none used at the start of the second level). In 1,275 recorded runs with 1.47 million reads (auto-touch-all, auto-touch109) **none touches the addresses where the card's pixel counts are stored** (20314080 to 2031C190), nor does any other
recorded SPU program. Those counts go to the main thread and to lights that are drawn on a condition. Not checked: whether the main thread turns a count into a mark that `elf13` reads.

**4. What the port adds:** `elf08` 21 % runtime (copies, transfers, [[particles-before]]'s check of each transfer) + 12 % waking workers; `elf13` 23.5 % runtime; byte order 12 and 9 %. Main thread: 0.41 of 2.33 ms at work is byte
order, the rest is the game's own code, flat (ten largest functions 26 %).

**5. Contended memory?** Locks: no. All workers together wait 33 / 53 us a frame for the job system's lock (of ~38 / 29 ms of jobs), spin 49 / 44 us on shared lines. **Not measured:** cache lines passed between cores, and
memory bandwidth. That needs the processor's counters (AMD uProf, as administrator).

**In reserve** (busy ms a frame, still): drawing thread 3.66, card 3.05, recorder 2.53. So shortening the path pays down to about 3.7 ms, then the drawing thread is the limit.

## Done since

1. The two faults: [[program-table]], [[sets-spread]]. 2. `elf13`'s function: [[visible-native]] halves the program: swinging view 1 % low 153 to 163 fps, 0.1 % 133 to 141.

**`work` is on upstream 1.1.0 since 2026-12-25** (the user: "We should be using 1.1.0 for our builds/testing."), and measured at the user's settings, level of detail 200 % ([data](../docs/data/work-1.1.0-2026-12-25.txt)):

| Raw frames, 1 % / 0.1 % low | still | swinging |
|---|---|---|
| our switches of the day before | 131 / 119 | 119 / 106 |
| + [[visible-native]] | 142 / 127 | 132 / 117 |
| + elf08 in four parts, [[list-transfers]] | 152 / 140 | 142 / 125 |

A core of its own for the main thread was tried and rejected ([[main-core]]): the processor is full, so less work helps, moving threads does not.

## Next (each needs the user's go)

0. **First: [[hidden-objects]]**: 41 to 93 % of the solid draws cannot be seen. It shortens the drawing thread, elf08 and the card at once.
1. **The drawing thread**: still view, busy 4.84 of 4.92 ms a frame, so nothing else shortens a frame there now. 2,460 draws; textures, state and vertices are its largest parts.
2. Swinging, the longest tenth: `elf08` still +1.2 ms, the main thread +0.4, `elf13` +0.5, shadow lists +0.3. No single one stands out any more.
3. A second recorder (4.4 ms a frame in the swinging view with the limiter's wait in it, 3.2 still).
4. Particles and skinning as less SPU work in all, now that it is known to slow the main thread.

## Tools

`k2xidle.py` (why the card stands idle), `k2xpath.py` (critical path, `--long`), `k2xwhere.py` (owners of samples), slow draws and growing maps in the recording (branch `feature/slow-draws`), all 2026-12-25.

## Dead ends

- The hitch is not the driver handing out memory: 0.16 to 0.36 ms a block of 64 MB, and none during play (run sd-1).
- It is not a circle of waits between a job, a block label and the queue either, as it first looked (cp-1): job and reader wait, but for the drawing thread, which is stuck in one draw.

## Timeline

- 2026-12-25: opened with the user's five questions; runs cp-1, sd-1, sd-2; both faults found. Later: `elf13` reads no occlusion result; both faults corrected; `elf13` native.
- 2026-12-25, night: `work` on 1.1.0; elf08 in four parts; an own core for the main thread rejected.
- 2027-01-02: closed, in a review of all notes.
