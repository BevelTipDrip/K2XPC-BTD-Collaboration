---
id: main-thread-waits
kind: issue
title: "The main thread waits: for the particle update in every frame, and in the 15 Hz logic tick"
state: done
priority: high
opened: 2026-12-23
updated: 2027-01-02
cards:
  - "[[particles-half]]"
  - "[[coroutine-wait]]"
  - "[[plain-jump]]"
  - "[[tick-watch]]"
  - "[[tick-spread]]"
  - "[[decals-first]]"
  - "[[queue-stages]]"
  - "[[list-halves]]"
  - "[[skin-native]]"
  - "[[particles-before]]"
  - "[[frames-ahead]]"
  - "[[game-arch]]"
  - "[[particle-feeders]]"
  - "[[main-waits]]"
  - "[[particles-late]]"
  - "[[ray-memory]]"
  - "[[lights-early]]"
  - "[[task-footprint]]"
issues:
  - "[[gpu-half-busy-uneven-frames]]"
  - "[[spu-work-on-the-gpu]]"
---
## Now (2027-01-02): done

The waits found here are gone or small on this PC ([release 0.2.0](../docs/data/release-0.2.0-2027-01-01.txt), part 2). What is left of the main thread is looked at on the Steam Deck, with newer numbers: the logic tick and what follows it in [[giant-ticks]],
command memory and the physics in [[deck-battle]].
Changed since: the draw lists wait for the particles of their own frame again. [[particles-before]] and [[particles-half]] cost more than they gave after the SPU programs were written anew, and are off since 2027-01-01 ([[spu-work-on-the-gpu]]).

## Before (2026-12-25, 18:30): what the object update consists of, and more time in hand

[Data](../docs/data/particles-half-2026-12-25.txt), B. Sampled with a build that knows its lines: 86 % of the update of all objects (sub_67B760) is the game's own code, 10 % Windows, 4 % our runtime. A quarter looked like one function and was a wait for the
soldiers' animations on the SPUs ([[coroutine-wait]]); it is 0.19 ms a tick now, 0.62 the night before. The rest lies in some 880 functions, none with more than 3 %: nothing there to write anew. Upstream has tried a profile-guided build of
the game code (docs\STATUS.md: about 1 %). So the way is time in hand when the tick comes: [[particles-half]] and the blocks of [[list-halves]] gave that, 1 % low standing 176 to 199 fps before the limiter, 236 at the monitor.

## Before (2026-12-25, 15:20): the tick in the second level

[Data](../docs/data/tick-2026-12-25.txt), [[physics-first]]. A tick is 7.2 ms of the main thread in four pieces, 2.6 of them waiting in the physics steps. The wait for the ray casts is mostly gone. What makes the longest frames now is the update of
all objects (sub_67B760, 2.2 ms in one frame), which has to stay whole (the card says why). Left to do: make it smaller (0.2 ms waking workers, 0.2 changing contexts: [[plain-jump]]; the soldiers, sub_165208, 1.15), or make ordinary frames
shorter, so that the lead of [[frames-ahead]] can take it.

## Before (2026-12-24, 05:00): the object update is mostly real work, and this spot has little left to give

Nothing built since [[tick-spread]] made the frames better. [Data](../docs/data/object-update-2026-12-24.txt).

- **The update of the objects** takes 1.5 to 1.8 ms a tick, not 2.1 (the sampler had slowed it down), and about 1.3 of it is the game's own work. Cheaper ends of its coroutines and a watching SPU worker saved 0.1 ms: [[plain-jump]] stays as a
  tidy small thing, [[tick-watch]] is rejected.
- **A tick makes a long frame (one in eight or nine) when two things meet:** it is longer than usual (2.1 to 2.3 ms against 1.7 to 1.9), and the draw lists of the frame before ended late, so that the main thread had less time in hand.
- **Draw lists end late** (the longest tenth of the rounds, 3.5 against 2.8 ms) because the longer half of the geometry pass does: 2.18 against 1.64 ms, of which 0.31 without a processor. **It is processor 0:** 95 % of the halves that begin
  there are held up, for 0.34 ms on average, 0 to 2 % elsewhere. That is where graphics interrupts land (MediEvil found the same).
- **Staying off it does not pay.** The whole game kept off it (KZ_AFFINITY=FFFE, two pairs): long frames 3.8 and 3.4 to 7.6 and 9.7 a second, and the light view's presents lose their evenness (237 to 204 fps). Only the six workers of the draw
  lists (one run of 8 s): the main thread gets slower. These and the main thread (CPU sets from outside, three pairs): 4.7, 3.0, 2.9 without, 3.2, 1.8, 3.7 with: no difference to stand behind.

At this spot the presents now have a 1 % low of 218 to 234 fps (nine runs) under a limit of 237. **What limits heavier scenes is not known:** the user's own play in busy parts was at 134 to 149 fps (run ahead2, before the last six changes).

**Proposed, not begun:** (1) the user's play test of the whole set in a heavy fight, recorded: it says what comes next; (2) the first clean branches for upstream ([[upstream-contributions]]).

## Before (2026-12-24, 04:00): the tick's pieces lie apart, and half of the long frames are gone

**[[tick-spread]]** (in `work`): the 15 Hz tick is four pieces that the engine does one frame after the other, at 240 fps within 8 ms. A quarter of a tick apart, long frames in the smoky view go from 7.2 to 3.9 a second, before the limiter
1 % / 0.1 % low 178 / 156 to 188 / 167 fps, presents 218 to 228 fps (middle of two runs each).

**What the remaining long frames are** (smoky, 137 and 135 in 35 s): about half lie at the tick itself, the update of all objects (sub_67B760: 2.10 ms in one frame, 0.35 of it standing still; the soldiers, sub_165208, 1.1 ms). The others
have no place of their own: in them the draw lists end late and the renderer waits for commands.

(Done since: the update of the objects and the late draw lists, above.)

## Before (2026-12-24, 03:10): the hidden wait found, and the smoky view reaches the limiter

**[[decals-first]]** with **[[particles-before]]** (both in `work`): the main thread waited 0.94 ms a frame for 0.1 ms of decal work that lay behind 500 particle jobs, and behind that wait stood the one for the particles. Both gone, and
with [[queue-stages]] the smoky view runs at RTSS's 237 fps with 1.55 ms a frame held back: presents 1 % low 172 to 174 fps before, 223 to 224 now, frame to frame p99 1.6 to 0.5 ms (two pairs of long runs).

**What is left:** before the limiter the frames are not more even with the stages (p99 2.1 ms; 1.4 without them, one run); the light view's 1 % low there is 209 fps with, 213 without. What makes those long frames now is not looked at.
The game's 15 Hz tick is the first suspect.

(Done since: what the long frames consist of, above.)

## Before (2026-12-24, 02:30): the command thread has room, and the game's own side sets the pace

**[[queue-stages]]** (`KZ_QUEUE_STAGES=1`, off, in `work`), after the user: "by splitting up the work into "stage A" and "stage B" and giving them "helpers" the performance for that game and PS4 ports in general improved massively." It
does what it should (renderer's thread 4.59 to 3.44 ms a frame) and the middle frame gets 4 % shorter, but the lows get worse: with the renderer no longer the limit the game does not get ahead any more, and its ticks show. For later.

**The recording itself cost 0.4 ms a frame** on the renderer's thread, mended ([[wait-audit]]). Without it the renderer needs 4.19 ms and waits 0.25: it is not the limit any more either.

**The game's side, smoky view, about 4.4 ms:** main thread 1.55 ms from the start of the particle update to the first draw-list task, the tasks 2.3 (now the shadow lists, elf06, end last), the main thread again 0.55.

**Proposed, not begun:** sample the main thread in the smoky view (`KZ_MAIN_STACKS`, k2xticktree.py) for those 2.1 ms: what is the engine's, what is K2XPC's own, what could run beside the tasks. "Finishing touches" (the user): every
switch that is off, looked at for what it still costs.

## Before (2026-12-24, 01:50): elf08 is split, and the command thread is the limit

**[[list-halves]]** (`KZ_LIST_HALVES=1`, in `work`): smoky view 5.29 to 4.80 ms, 1 % / 0.1 % low 149 / 137 to 164 / 147 fps, frame to frame p99 2.2 to 1.75 ms, in two pairs of long runs. With [[skin-native]] as well 4.61 ms, 172 / 159 fps,
1.38 ms (one run): with the chain shorter, less SPU work begins to count.

**What sets the smoky frame now: K2XPC's command thread**, busy 4.75 of 4.88 ms, about 2.8 us for each of 1,690 draws. The card works 3.0 ms. The main thread waits 1.1 ms for the lists and 0.4 for the command thread's side.

**Proposed, not begun:** see where those 2.8 us go (`KZ_GPU_PROFILE` samples that thread), then take work out of it or give part of it to another thread.

## Before (2026-12-24, 01:20): one chain of steps sets the frame, and elf08 is its longest

**"The cores are full" (below) is withdrawn as the reason.** [[skin-native]] took 5 of 36 worker-ms off a smoky frame, and elf13 (1.40 to 1.34 ms) and elf08 (2.30 to 2.29) took as long as before, and the frame too. Upstream's STATUS.md
says so already: "one chain per frame, main thread [...] elf13 [...] elf08 [...]. More workers do not shorten it."

The chain, smoky view, frame 5.3 ms: main thread from the update's start to the lists 1.6, elf13 0.9 until elf08 begins, **elf08 2.3 on one worker**, the rest 0.5. Beside elf08, elf07 and the lights and shadows are done 1.2 ms before it.

**Proposed, not begun: elf08 in two halves**, as [[particle-feeders]] did with wws03. Seen in a recording: it reads one list (3.6 KB in the run looked at), for each entry the object's 240 bytes, and writes commands in blocks of 16 KB; at the end
two words for elf09 and its counters. **At best about 1 ms of 5.3**; then the command thread is next (4.25 ms a frame). To find out first: how the blocks of commands are linked, so that the second half's come after the first's.
In every run elf08 also adds some 330 jobs to jm_gfx and makes 1,360 conditional stores, on lines that all workers use.

## Before (2026-12-24, 00:50): waiting less does not help while the cores are full

**[[particles-before]]** (the user's idea: the particles of the frame before; rejected): works, with the right picture, and wins nothing. The wait for the update is 0.20 ms a frame since [[particle-feeders]], not the 1.0 to 1.2 written
below: that was how long the update takes, not how long the main thread waits. The lists then ran beside the update and took 0.4 ms longer.

**What is left is less work, not another order** ([data](../docs/data/particles-before-2026-12-24.txt)): 9.9 processor threads busy on 8 cores in both views; 35 worker-ms of SPU work in a smoky frame of 5.3 ms. Next is
[[spu-work-on-the-gpu]]: particle vertices (wws01, 5.0 worker-ms) and skinning (wws23, 5.4). Also worth a look, cheap: two threads spin while they wait and take room from the workers (2.45 ms of the main thread a frame).

## Before (2026-12-23, 23:35): the tick is hidden where there is time to spare

**[[frames-ahead]]** (`KZ_FRAMES_AHEAD=2`, in `work`): light view 1 % / 0.1 % low 185 / 161 to 212 / 192 fps and better, frame to frame 1.9 to under 0.9 ms; smoky 141 / 127 to 149 / 139.

**The user, after playing with two particle programs:** "the longest frames appear to line up with the same pattern that the "light" view had. [...] We're still dragged down by that repeating long frame/tick in both views [...] Really, we want the
work done every frame on the CPU side to be the same, right now the difference can be HUGE". Measured in that play, heavy part: ordinary frames 5.5 ms, the first of a tick 6.7.

**What sets the frame now**, smoky view: the main thread waits 2.4 ms for the draw lists (627CC) and not for the card any more; the queue waits 0.9 ms for commands; the card works 3.1 of 5.1 ms. So the chain main thread, visibility, geometry (elf08) is
the longest again. The user: "lots of other SPU actions that run long would probably benefit from using data from the previous frame." Next, in this order:
1. The draw lists beside the main thread's next frame ([[cpu-one-frame-ahead]]), now that the card's side does not hold it: what the chain reads of the game's data needs a copy (132 KB a frame change).
2. The particles of the frame before, for the rest of that wait (1.2 ms).
3. The queue's own 4.3 ms a frame on one thread, and whether the card's 3.1 ms are all work (the user doubts it).

## Before (2026-12-23, 23:00): the particle update on two programs works

**[[particle-feeders]]**, the user's idea, in `work`, off unless `KZ_PARTICLE_FEEDERS=2`: the update takes 1.31 ms and not 2.03 (smoky), 1.14 and not 1.73 (light). In two pairs of long runs the smoky view's middle frame is 0.6 ms shorter and its 1 % low
7 to 8 fps higher; in the light view the 1 % low 14 to 16 fps higher and the long frames of a tick nearly halved.

**What is left of the wait:** the update still ends about 1.2 to 1.3 ms after it begins; its jobs' own work, 5 ms on six workers, would be 0.9. Three programs win no more. Next:
- **The particles of the frame before** (below): the whole rest of the wait.
- The smoky view's frame-to-frame change got larger (2.2 to 2.65 ms p99): what makes its long frames now is not known.
- The two waits for Havok in a tick (0.5 to 0.9 ms each).

## Before (2026-12-23, 22:35): what holds over longer runs

35 seconds a view, before the limiter ([data](../docs/data/long-runs-2026-12-23.txt)):

| | upstream's default (`KZ_ASIDE=2`) | all but the ray memory | all |
|---|---|---|---|
| smoky, 1 % / 0.1 % low, frame to frame p99 | 93 / 81 fps, 3.89 ms | 126 / 111, 2.07 | 133 / 121, 2.02 |
| light, the same | 152 / 136 fps, 2.36 ms | 184 / 156, 1.61 | 174 / 149, 2.17 |
| light, frames 1 ms over the middle, a second | 23.1 | 3.7 | 5.2 |

- **What holds:** the switches together. **What does not:** single gains in the light view from runs of 12 to 15 s ([[ray-memory]], [[game-arch]], partly [[lights-early]] and [[main-waits]]). From here on: 35 s a view, and for the tick its own
  frames, not the lows.
- More programs that hand out particle jobs: still a crash ([[particle-feeders]]); the list is not shared, as first written.

## Before (2026-12-23, 21:55)

- **Faster SPU code:** reading numbers differently won nothing ([[spu-numbers]]); **the same code built for AVX-512 did** ([[game-arch]]): in the light view two thirds fewer long frames in both pairs of runs, the wait for Havok a third shorter.
- **The particle update on more workers** (the user: "it might be worth seeing if the particle work could be paralellized"): the program that hands out its jobs is made to share its list, but a second one crashed
  ([[particle-feeders]]). What it needs for itself is to be read next.
- **The particles of the frame before** (the user: "if the particle data is causing a large wait, using [data] from the previous frame might be an option, which leans into our "frame behind" domain of fixes"): not built. What
  [[particles-late]] showed: reading while the update writes makes them flash, so the draw lists need a whole copy, made when an update is done: the 240-byte records, the blocks of 128 bytes in larger lists (not understood
  yet), and the scene's lists, which sub_4E0E00 changes. The vertices the card reads would be of the new frame unless kept too. At best the whole wait, 1.3 ms a frame and 2.3 in a tick.

## Before (2026-12-23, 21:20): the update itself has to get shorter

1. **Done:** the mouse code's questions to Windows ([[main-waits]]). The first frame of a tick 5.19 to 4.21 ms (p50), long frames a tick 0.52 to 0.36, light view 1 % / 0.1 % low 167 / 150 to 178 / 160 fps (one run each).
2. **Tried, rejected:** the draw lists without waiting for the particle update ([[particles-late]]): particles flash, lows worse.
3. **Measured now** (run plate-off1, where a hook recorded the wait): the main thread waits for the particle update **1.3 ms in an ordinary frame of the light view and 2.3 ms in the second frame of a tick**; its own work is 1.2 ms of 4.2.
4. **Why the update takes so long** ([data](../docs/data/particle-update-2026-12-23.txt), the user's run, 888 frames): 435 jobs of 6 us, **handed out by one program on one worker (wws03), which takes 1.24 of the 1.56 ms**, 2.9 us a job. 2.7 of its 6 workers are busy
   on average; the last job ends 0.32 ms after the feeder. All the work on six workers would be 0.65 ms.

5. **What wws03 does** (run "feeder", 21:22, 77,319 samples in the first, smoky view; [data](../docs/data/particle-update-2026-12-23.txt)): it computes. 79 % in its own translated code, the hottest twelve places of 64 bytes
   hold 7 % together, so no loop that waits; 21 % in the runtime (transfers 11 %, copying 5 %). So cheaper transfers in the runtime would win 0.25 ms at most. (Corrected: this said 0.6 to 0.8 before the samples.)

**What is left to try, not built:**
- **Faster translated SPU code.** The recompiler reads a single number with about four instructions where one might do (seen in wws04, not measured). It would help this program, elf08 (2.4 ms on one worker, on the frame's critical
  way) and all of the 42 worker-ms a frame. First a measurement: one program both ways, outside the game. Needs a rebuild of the game code.
- The list that wws03 goes through cut among workers, as with [[ray-split]]: what it shares from one particle system to the next is not known.
- Then the Havok waits (0.8 and 0.9 ms in the two frames of a tick).

## Before (2026-12-23, 21:00)

**The user**, with RTSS's graph and its spike in every tick: "those spikes are definitely pulling the .1% lows down in the lighter views (and probably heavier ones) [...] our measurments will be skewed untill
that's dealt with. The amount of time that tick takes seems egregious for the age of the game, so there has to be a lot going on that's not real work. Either way, we should go after it."

[Data](../docs/data/main-thread-2026-12-23.txt): samples of the main thread in the light view (run light-stacks, 16:29, **before** [[ray-memory]]) and the user's run of 20:39 (with it).

### Every frame: the draw lists wait for the particle update

**Measured.** Of the main thread's time 36 % is the game's own code. 27 % is one wait, sub_004E0E00 (called at 27709C, right before sub_0051BC00 starts the draw lists): it sleeps 1 us at a time until the
particle manager's count at +30164 is zero, about 1.2 ms a frame. MAIN_WAIT does not show it, because each sleep is under 15 us; so it was hidden in "at work" and in "main thread alone".
- In the user's run, in all of 3,560 light and 759 smoky frames with their jobs, **no particle update job (wws02) runs any more when elf13 starts, and the last ended 0.08 ms (light) and 0.15 ms (smoky) before it**.
- The update takes 2.0 ms from the first job to the last (0.5 to 2.5 ms of the frame). Its jobs come from one program on one worker, wws03, which runs 1.6 ms and ends 0.4 ms before.

**Proposed, not built:** begin elf13 and elf11 (what is visible) before that wait and hold only elf08 (the draw lists) until sub_004E0E00 is done. The way of [[lights-early]]. At best the length of the two: about 1.0 ms of 5.8 at the
smoky spot, 0.6 of 4.2 in the light view, **in every frame**, which is also time in hand for the tick. **Only if** elf13 and elf11 read nothing that the update, wws03 or the end of
sub_004E0E00 writes. To find out: the recorder of [[task-footprint]] for wws02, wws03 (and wws01, wws23 for [[spu-work-on-the-gpu]]) too.

### The tick

**Measured**, code that runs only in ticks, 7.4 ms a tick, over about three frames:

| | ms a tick | what |
|---|---|---|
| waiting for ray casts | 1.7 | sub_00508098 before each of the two physics steps, reading a job list's state in a loop. Before the ray memory a step began 0.01 ms after the last ray job (p10 to p90); **with it mostly not any more** (p50 0.19, p90 1.10) |
| waiting for Havok | 1.6 | 4FBEB8, elf00 then elf01 on four workers each, twice |
| our own mouse and keyboard code | 0.45 | `mapped()` in kbm.cpp asks Windows by VirtualQuery about a memory address, in looking, zooming and moving |
| faults of the write watch, waking workers, the rest outside the game's code | about 0.6 | |
| computing | about 3.1 | the game's objects (sub_0067B760), its logic (sub_00326920) |

In the user's run the first frame of a tick has 2.0 ms more work than others and 0.7 ms of waiting for Havok; 1.7 ms of it goes where other frames wait for the limiter; the rest is the spike, 5.50 against 4.22 ms (p50). The second physics step
is in the next frame, which is seldom long.

**Proposed, in this order:** 1. `mapped()` without VirtualQuery (ours, no risk for the game). 2. The step above, for time in hand in every frame. 3. The two waits for Havok: whether the main thread can do other
work of the tick meanwhile.

## Timeline

- 2026-12-23: opened.
- 2027-01-02: closed, in a review of all notes.
