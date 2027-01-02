---
id: spu-work-on-the-gpu
kind: issue
title: "Move SPU work whose results only the GPU draws to compute shaders: particles (with their ray casts), skinning"
state: in progress
priority: high
opened: 2026-12-23
updated: 2027-01-02
cards:
  - "[[skin-native]]"
  - "[[particles-before]]"
  - "[[ray-memory]]"
  - "[[particle-rays]]"
docs:
  - study-medievil-performance.md
issues:
  - "[[gpu-half-busy-uneven-frames]]"
---

## Now (2027-01-02): hardly anything is translated any more; a quarter is between the programs

- At the bridge on the Steam Deck the SPU workers took 35.7 ms a frame in 0.1.1, 19.3 on 2027-01-01, 17.6 with the new defaults ([data](../docs/data/bridge-main-thread-2027-01-01.txt), 10, 13 and 17). Only 1.65 ms is still translated code.
- **On by itself since f495187** (on the fork, in the user's versions): particles in every frame without older ones (`KZ_PARTICLES_BEFORE` and `KZ_PARTICLES_HALF` off), and a worker looks 10 times before it sleeps where there are 8 threads or fewer.
  Together some 5 % less processor work on the Deck; nothing lost on the PC (parts 14 to 17).
- **What is left and no program's own work** (part 13, before that change): copying 1.9 ms, the translation's transfers 0.55, the kernel 0.54. Visits of the native job manager 1.56 ms ([data](../docs/data/cheaper-work-2026-12-31.txt), 7).
- **On the card so far:** skinning ([[skin-card]]). Particles on the card: not begun; on the Deck see also [[deck-shared-memory]].
- Every program written anew and what it brought: [PERFORMANCE.md](../docs/PERFORMANCE.md), "SPU code written anew". How to write one: [spu-rewrite](../docs/spu-rewrite.md).

## The aim: all of it written anew (the user, 2026-12-28)

"Long term, I think we truly do want to fully re-write the SPUs, unless we have a breakthrough that makes the overhead negligible, it's "death by 1000 cuts", it all adds up. Your idea to make running then cheaper is probably a good idea, though we
should make sure it makes way for fully re-writes, ideally informing our framework. I am also not opposed to deploying sub-agents to help with the SPU re-writes."

On the Deck a fifth of all processor time runs the SPU machine itself ([data](../docs/data/deck-pull-requests-2026-12-28.txt)). The user on this order: "Yes, everything you mentioned sounds like the right path." **(1) is done** (2026-12-28, branch `feature/job-tapes`, `tools/k2xtapes.py`, [how to](../docs/spu-rewrite.md)): 1,468 jobs of 14 programs from the second level run again exactly, in seven seconds. The order: (1) a recorder of real jobs with what goes in and what comes out, and a program that runs them without
the game, the translated one against the native one: so several can work at once, and no launch is needed to check. Recordings hold game data: never in git. (2) The job manager (policy0) natively, handing jobs it knows straight to a function that
works on the game's memory, as [[skin-native]] does by hand (5.7 to 1.8 ms). (3) Program after program, by what each costs on the Deck.

**Where it stood on 2026-12-28, 21:00:** five programs are C++ that works on the game's memory: elf08, wws02, wws24, elf19, elf20. All SPU work at the second level: 22.9 to 13.4 ms a frame ([data](../docs/data/native-jobs-2026-12-28.txt)). Branch `feature/native-jobs`
(local), all switches off unless set. Being written: wws03. Next by cost: wws01, wws05, elf07 and elf06 (nearly the same writer of commands as elf08), wws04, elf13. **On the Deck** ([data](../docs/data/deck-native-2026-12-28.txt)): standing 52.8 fps before today, 56.7 without the needless copies, 60.0 with the five programs, at full particle rate; a
fifth less processor time. The main thread needs 9.2, 8.8, 7.3 ms a frame though its code is the same: the copies did push its data out of the cache.

## Particles (2026-12-25)

Asked by the user ("let's look into the particles. It might be worth looking into the possibility of re-writing that function ourselves"). Built: [[particle-vertex]], [[spu-clear]]. Found on the way, not built ([data](../docs/data/particles-2026-12-25.txt)):

1. **Vertices for nothing:** 19 to 34 % of the vertex jobs in heavy views are for systems that are not drawn, mostly out of view, half of them for more than 1,000 frames. The engine marks a system when it is seen (+7C) and never looks at it here.
   Worth some 0.7 worker-ms now. Has to know in advance what comes into view: a wider view than the picture's, or smoke comes two frames late at the edge.
2. **Done: [[particles-half]].** What it said: every frame or every second one: the whole update (wws02, 03, 01, rays: some 14 worker-ms) runs 230 times a second. Every second frame, spread over both, would halve it. World places stay right, as the card turns them; fast sparks would
   move in steps of 8.7 ms. For the user's eye to decide.
3. **Done: [[light-probes]], with a framework for the next ones, [[native-functions]].** Light probes (wws05, 2.9 worker-ms, 560 runs of 5 us): nine functions, three make half of it: the easiest program to do natively as a whole.
4. wws02 natively: no single spot; a third of it is transfers, half of those atomic.

## Before (2027-01-01, night): hardly anything is translated any more; a quarter is between the programs

At the bridge on the Deck the SPU workers take 19.3 ms a frame (35.7 in 0.1.1), and only 1.65 of it is translated code ([data](../docs/data/bridge-main-thread-2027-01-01.txt), 13). 5.5 ms are not the programs themselves: copying 1.9, the particles kept for the draw lists
1.3 ([[particles-before]]), handing out jobs 1.2 (0.8 of it a worker that looks 100 times before it sleeps), the translation's transfers 0.55, the kernel 0.54.
Asked 2027-01-01: two runs with switches that are there, `KZ_SPINS=10` and `KZ_PARTICLES_BEFORE=0`. Upstream found longer looking slower; shorter was not tried.
**Run the same evening (part 14 of the data):** `KZ_SPINS=10` 18.6 ms of SPU work for 19.3 and nothing lost; `KZ_PARTICLES_BEFORE=0` 17.4, all threads 42.3 for 45.3, and 9 missed refreshes instead of 39 to 140: see [[particles-before]].
Once more with both together (part 15): 41.4 ms for 44.9, 12 missed for 40. On the PC half rate brings nothing any more (part 16). **Done (f495187, on the fork): `KZ_PARTICLES_BEFORE` and `KZ_PARTICLES_HALF` off everywhere, a worker looks 10 times with 8 threads or fewer.** On the user's Deck and in the PC's test version since 23:00. Part 17: some 5 % less processor work, 9 to 35 missed refreshes for 39 to 140.

## Before (2026-12-31, 15:40): skinning is on the card, and the sound is native

**[[skin-card]]**, **[[mix-native]]**, **[[mp3-native]]**, **[[decals-native]]**, **[[list-start]]**: on the Deck all SPU programs together 23.6 to 15.3 ms a frame ([data](../docs/data/skin-card-2026-12-31.txt), 5). Since 15:45 also **[[lights-list-native]]** and **[[schedule-native]]** (elf09, elf11).
**What is left there** (second level, ms a frame): wws02 particles 2.8, wws04 ray casts 1.5, elf08 1.4, elf13 1.3, elf04 1.1, wws01 0.9, elf15 threats 0.9, wws24 0.7, wws23 0.7, elf09 0.6, wws05 0.6, elf01 0.6.
**The largest cost outside of all of them** (an audit of the user's battle by a sub-agent): between the jobs, in the job manager that is only translated, some 6 ms a frame without the recorder, 2.5 us a job, of which the 770 small particle jobs take 3.4. To decide by the user: fewer, larger particle jobs.
How it would go (read, not tried): wws05's light inside wws03 (take the system's lock at +200, write +170, let go; the count of light jobs at +C8 stays one up for the run); several systems in one wws02 job (the running count +C must match what the jobs take off; a job into the list before the ready count
rises; systems that still wait for rays, +158, last; one that is given back needs a job of the old kind). To measure first: how much longer wws03 gets, as every frame waits for it.
**Corrected:** elf13's own share lies inside elf13; the battle's total is 29.7 ms, not 31.2.

## Before (2026-12-31): the user asks for skinning on the card again

"We had discussed moving skinning to the GPU, would doing that also reduce the draw calls? As I understand it, it would. The deck also has lots of room to spare on the GPU [...] so anything that can be moved off of the CPU to the GPU will likely increase performance." It does not lower the number of draws: each mesh is drawn as often as before. But what set it aside in December (the frame got no shorter with less work beside the chain) no longer holds: on the Deck in the battle the processor is the limit, and wws23 is its largest item, 5.23 of 31.2 ms a frame, although native. On the PC the drawing thread is the limit, and skinned vertices are most of what it copies (700 of 1,012 draws with vertices from the SPUs, [data](../docs/data/bridge-2026-12-31.txt), end). Proposed to the user as the next step, before one buffer for all draws' data.
**To settle first:** does the main thread read skinned vertices (no other SPU program does, [[skin-native]])? The kernel in skin.cpp is the reference.
**Being rewritten since 2026-12-31 by helpers, each on a branch of its own:** wws27 (feature/native-mix), elf21 and elf22 (feature/native-mp3), elf09 and elf11 (feature/native-lights-list); and a look at what is only partly native.

## Before (2026-12-24, 01:20): skinning is three times as fast on the processor, and the frame no shorter

[[skin-native]] (`KZ_SKIN=1`): the format is known in full and checked over 527 million vertices. Skinning costs 1.8 worker-ms a smoky frame, not 5.7. **The frame did not get shorter**, so the card would not make it so either: skinning
is beside the chain that sets the frame ([[main-thread-waits]]). What the card would still save: those 1.8 ms and 2.6 to 3.8 MB of vertices sent a frame. **Set aside** until the chain is shorter and the workers or the
command thread are the limit. The kernel in skin.cpp is then the reference for the shader; `b.pre` of a batch (gpu/vk.h) is the place for the dispatch.

## Before (2026-12-24, 00:50): this is next

Everything that changes only the order of the work has been tried or is done; the cores are full ([[main-thread-waits]]). Smoky view now, worker-ms a frame of 35.0: update wws02 5.4 and wws03 1.3, **skinning wws23 5.4, particle
vertices wws01 5.0**, ray casts wws04 4.0, wws05 2.2, draw lists 5.1. Skinning puts out 2.6 MB a frame and wws01 0.4 (run touch-all), which are sent to the card again as vertices.

**First step, not begun:** record what wws23 and wws01 read and who reads what they write. If only the card does, skinning first: one program, a known kind of work. The recording touch-all has both already.

## Before (2026-12-23, late night): fewer rays, and the light view is even

Steps 1 and 2 below are done: [[particle-rays]] (the test) and **[[ray-memory]]**: 64 % of the particles' rays are not cast any more. Light view 1 % / 0.1 % low 171 / 141 to 215 / 193 fps, frame to
frame p99 1.67 to 0.51 ms; smoky view p50 6.26 to 5.77 ms, its lows hardly.

**What is left**, smoky view, worker-ms a frame (41.7, from 49.3): particles 18.7 (ray casts 6.8, update 6.1, wws01 6.1), draw lists 7.4, kd-tree 6.8, skinning 5.7, the rest 3.0. On the way that sets the frame's
length: the main thread alone 2.6 ms, elf08 on one worker 2.4 ms.

**Proposed next** (the user on step 3: "This one will likely be a big improvement."): wws01 and skinning (wws23), about 12 worker-ms, if their results are only drawn. First to find out: what they read and write, and who else reads it.

**The user on running ahead, 2026-12-23:** "It's worth revisiting the run-ahead later, I was assuming when we said "run ahead" it would encompass the SPUs too. I imagine the performance is largely dictated by
the SPU work, and waits caused by the SPU work." So [[cpu-one-frame-ahead]] again when there is room on the workers.

## Before (2026-12-23, night): this is the limit now

Particles are 26.2 of 49.3 worker-ms a frame at the smoky spot and 17.2 of 35.4 in the light view, and the workers are full for most of the frame ([[cpu-one-frame-ahead]]). All of it is
done **for every drawn frame**: at 160 fps five times as often as at the 30 the game was made for.

**Proposed, not built, in this order:**
1. A test: every particle ray answered with "nothing hit" at once (as `KZ_PARTICLE_RAYS=0`, [[particle-rays]], now without the mistake that crashed it). It says how much shorter and
   evener the frames get with 14 worker-ms less.
2. If it helps: particles cast their rays at a fixed rate, some of them each frame, not all in each.
3. Then the update and the drawing of particles on the card, and skinning, as below.

## Before (2026-12-23)

**The user, 2026-12-23:** "For something like ray casts, could it make sense to run those calculations with GPU compute
instead? There may be other things dome on the SPUs that would be much faster on the GPU." And 2026-12-22: "The PS3 [...]
often unloaded work the GPU would normally do onto the cells cores. But on the PC, the penalty for moving that data around
is HUGE."

**Measured** (run occ-off, 2,312 frames with every job): 44.9 worker-ms of SPU work a frame.

| Program | worker-ms a frame | Who uses the result |
|---|---|---|
| wws04 ray casts | 11.7 (26 %) | particle update (below) |
| wws02 particle update | 6.1 (14 %) | particle vertices, ray casts |
| wws23 skinning | 5.9 (13 %) | drawing [not checked: only drawing?] |
| elf04 kd-tree | 5.9 (13 %) | not known |
| wws01 particle vertices | 4.9 (11 %) | drawing |
| wws05 light probes | 2.1 (5 %) | drawing [not checked] |
| elf08, elf07, elf06, elf13 draw lists, visibility | 4.4 (10 %) | the command queue: stays on the CPU |
| wws03 particle manager | 1.7 (4 %) | particle update |

- **The ray casts are the particles'**: in five runs only the particle programs start their list; the "ray casts themselves"
  (2.43 a frame) are the job manager putting a count back, not new rays (card particle-rays). Particles then are 24.4 of 44.9
  worker-ms (54 %).
  It would fit the user's observation that the card gets close to 100 % where there is little smoke.

**Read in the code** (1.29), where the main thread waits for the ray casts: it reads no result there.
- 4E07DC (every frame): waits for jm_havok and jm_particles, then swaps the particle system's two buffers.
- 508148 (some frames): waits for jm_havok inside the physics step, before objects are removed from the physics world: the
  rays must not read a world that changes [inferred].

**What a trip to the card costs here** (measured, same run): 0.2 ms from submit to start (p99 1.1), 0.05 to be noticed (p99
0.3). So a result the CPU needs in the same frame costs about 0.3 ms, 1.4 at worst; one that only drawing uses costs none.

**What the ray casts do** ([data](../docs/data/raycasts-2026-12-23.txt), 630,000 samples, development build):
- Two functions take 74 %: f_0c9c8 39 %, f_06c58 36 % (upstream's `docs\RENDERER.md` names both as next gains).
- f_0c9c8 calls itself and jumps through a table for each byte it reads: 19 % of its time is in that one fetch and jump. An
  interpreter of a byte code, by its shape Havok's collision code (MOPP) [inferred]. f_06c58 walks a tree over the world and
  calls the test of each shape, down to f_0c9c8 [inferred from the call chain].
- **As it is, a poor fit for a GPU**: one unpredictable jump after another, each depending on the last. On the card it has to
  be something else: particles against the depth buffer, or rays against a tree made for it.
- One burst a frame: 29 jobs, 11.3 to 11.6 worker-ms in 5.0 ms on 5 workers (p50); the particle update runs beside 98 to
  100 % of them. The longest job (p50 1.9 to 2.3, p90 4.0 to 4.7 ms) starts 1.4 to 1.5 ms into it. The same work spread evenly over the
  same workers: 2.4 to 2.5 ms.
- Upstream found the same chain (`docs\RENDERER.md`, 2026-12-15): particle update, skinning, ray casts, particle vertices.
- Each scalar the SPU code reads is a 16-byte load, two shuffles and a move to a general register, where one load with a
  byte swap would do: a change to `tools/spurecomp` that would help every SPU program [gain not measured; needs a rebuild of
  the game code].

**Order to try, none built:**
1. The upper limit first: a switch that answers particle rays "nothing hit" at once. Particles then fall through the ground;
   the frame times say what all of the steps below can gain at most.
2. Keep the main thread from waiting for them: particle rays against a copy of the world, or a frame late.
3. Particles as one chain on the card (update, collision, vertices): no ray casts, no vertices uploaded. Large: the game's
   particle formats and programs have to be understood and rewritten.
4. Skinning on the card: the smaller first step into compute, and fewer vertices uploaded.

**Not on the card:** rays that decide the game (bullets, sight of the AI): their results must be exact and come back at once.

## Ruled out

## Evidence

## Timeline

- 2026-12-23: cheaper than a rewrite, first: ray jobs away from skinning (`KZ_ASIDE=1`: 0.1 % low 77 to 97 fps, one run) and
  cut into pieces for idle workers (ray-split, built). What the card could still take over is judged after those.
- 2026-12-23: opened on the user's idea; shares, askers and the two waits read.
- 2026-12-23 01:04: the user's run with the development build and `-Stacks wws04`, read: two functions, one byte-code interpreter.
- 2026-12-23: the user: build the test. `KZ_PARTICLE_RAYS=0` built ([particle-rays](../changes/spurs/particle-rays.md)), not run yet.
- 2026-12-29: raycast-native done (the Deck's explosion: 2 missed refreshes instead of 50). Being written: [[physics-native]], [[kdtree-native]]. **What is left on the Deck by the time the runs take** (re-on, 99 s with an explosion, 25.4 ms a frame in all, waits in the runs counted): elf04 5.0 (a third to a half of it waiting), **elf13 visibility 4.4 (and 1.3 more in the workers
  that help it)**, skinning 2.8 (native), elf01 2.4, particle update 1.5 (native), sound elf22 1.2, elf00 1.2. The user: "Is it worth a analyzing visibility too?" Yes: it runs in every frame, not only in explosions, at the head of the chain of the draw lists; it reads 944 KB a run and writes 94, has 24 functions, and 40 runs are on tape (`tasks`): 588 us as translated,
  193 with KZ_VISIBLE (355 the first time: the copying). KZ_VISIBLE, views-shared, quality-keep and hzb hook into it: a whole program would have to take all four along.
- 2027-01-01: the workers at the bridge by function; older particles and half rate off, idle workers sleep sooner.
