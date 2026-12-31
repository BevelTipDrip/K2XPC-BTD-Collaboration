# K2XPC speed patches: handoff

For the author of K2XPC (dodoflump). Made by Ash01Live's fork, 31 December 2026.
**Base: tag `v1.2.1` (86e3b08).** Speed only: no graphics changes, no DLSS, no HUD, weapon or input changes.

| File | What | Size |
|---|---|---|
| `01-processor.patch` | scheduler, threads, SPU programs, engine functions, C++ and Python translator, tests | 65 files, +2603 / −713 |
| `02-renderer.patch` | the queue thread, uploads, how work is handed to the graphics card, tests | 10 files, +173 / −58, needs 01 |
| `03-docs.patch` | this text as `docs/SPEED.md` (comments in the code refer to it) | 1 file |
| `extras/` | not needed: the recorder that proves SPU code byte for byte, one more idea as a diff | |


**What K2XPC changed when it took this in (31 December 2026, on top of 1.2.1; patches as sent: build/snapshots/issue-184):**

| Where | What was wrong | Now |
|---|---|---|
| `vk.cpp` chores_settle | "all batches" + 1 is 0: from the first label on no copy that was put off was waited for; five of 116 recorded pictures differed a little | all 116 are the same as 1.2.1's |
| `state.cpp` still_drawn | a remembered picture stayed after the game had taken its memory back, and with MSAA 4X or 8X after another way of reading it | both are compared |
| `vk.cpp` 5.2 | went by the size of the card's memory; a refusal ended the game | 3 GB must be free (VK_EXT_memory_budget), and a refusal means the way of 1.2.1. `KZ_DIRECT_FREE` |
| `vk.cpp` 5.10 | asked a full card again with every picture | once |
| `texture.cpp` copy_texels | turned bytes around inside the card's memory, which is slow to read | in a buffer of its own |
| `state.cpp` 5.11 | has no effect: 1.2.1 already takes the newest count | `KZ_NEWEST_COUNT=0` waits again |
| `spu.cpp` number_raise | two who helped at once could leave the lock's owner, the engine's physics thread too, with a wrong priority for good | one of them, and only then the note |
| `spu.cpp` put_off | an event sent with the lock in hand was lost when the queue was full | sent again until it has arrived |
| `spu.cpp` Number | memory used again for a counter would have waited 20 ms at each step | after three vain waits it is no lock any more |
| `spurs.cpp` kick | below 12 threads all sleepers were woken for each job again | as many as can use it, as in 1.2.1 (hands_wanted) |
| `spu_native.h` ParticleHalves | up to 94 % of the buffer in use: a part could be too small and leave particles out for a frame | 85 % |
| `room.cpp` | a core for the queue thread with six cores, and on processors with two third-level caches | not with fewer than eight; two caches: left to Windows |

---

## 1. In short

**Measured directly against your 1.2.1, same machine, same input:**

| What | 1.2.1 | patched | |
|---|---|---|---|
| Collisions, one run (elf01) | 3324 us | 1772 us | **−47 %** |
| Visible surfaces, one run (elf13) | 1409 us | 588 us | **−58 %** |
| One light probe (wws05, 600 to 950 a frame) | 1.8 us | 0.5 us | **−72 %** |
| Queue thread, five recorded fights | 3.5 to 7.6 ms | 2.7 to 6.6 ms | **−12 to −21 %** |

**Seen in the game, in our fork** (1.1.1 plus our own graphics, so not a comparison with 1.2.1). One PC only: Ryzen 7 7800X3D, RTX 4080, 3440x1440, DLSS Quality, limit 172 fps. The figure is the slowest stretch of 300 frames in the busiest fights:

| Step | fps | What came in |
|---|---|---|
| before | 118 | |
| tree searches in C++ | 137 | you have your own since 1.1.1 |
| lights before geometry's own work | 141 | 4.5 |
| a core for what the frame waits for | 151 | 4.1 |
| a core for the queue thread | 156 | 4.1 |
| (more graphics features and busier fights from here on) | 147 to 154 | |
| geometry and particles on 2 to 3 threads, card fed without gaps, the frame's own jobs first, label sleep, counts | **171.8** | 4, 5, 6 |

**There is no in-game A/B of 1.2.1 against 1.2.1 with these patches.** That is the first thing worth doing on your side (section 3).

---

## 2. How to put it in

```sh
git checkout -b speed v1.2.1
git apply --index 01-processor.patch && git commit -m "Speed 1: processor"
git apply --index 02-renderer.patch  && git commit -m "Speed 2: renderer"
git apply --index 03-docs.patch      && git commit -m "docs/SPEED.md"
```

- **Players:** the game code is built anew once at the first start (`kSetupVersion` 1 → 2, `kGameLinkVersion` 2 → 3). No shader is compiled again.
- **Your package script** copies one more file: `tools/pgo/spu_windows.profdata` → `sdk/game/spu.profdata`. It needs LLVM 19 (you ship 19.1.5). **If you change the compiler, renew or drop this file:** an older clang refuses it and the player's build would stop. Without the file everything still works.
- **Re-record `tools/pgo/runtime.profdata`** after merging. Many functions of the exe changed and lose their counts until then, silently. In our fork the old counts fitted only 16 % of the work.
- **On a later version than 1.2.1:** `git apply --3way`. Conflicts are likely in `spurs.cpp`, `spu.cpp`, `gpu/state.cpp`, `gpu/vk.cpp`.
- `-DKZ_SPEED_LOG=ON` (CMake) adds lines to the log every 600 frames: how long the main thread, the queue thread and the recorder work and wait, geometry's threads, rays, collisions, the physics' lock. Leave it off for releases.

---

## 3. What to look at first

1. **Same save, same fight, limit off, 1.2.1 against the patches.** Compare the slowest stretches, not the average.
2. **Your PC (13700KF) has two kinds of cores.** `room.cpp` only binds threads where every core has two threads, so on yours it leaves everything to Windows (log: `room: 16 cores, left to Windows`). Geometry still uses three threads there, untested on such a processor. Compare `KZ_HALVES=0`, `2` and `3`.
3. If anything looks wrong, section 7 has a switch for nearly every single change.
4. Log lines that should appear: `geometry on 3 threads`, `physics: 6 tasks for a step instead of 4`, `frame memory: 180 blocks`, `gpu: ... written straight into it` (with Resizable BAR).

---

## 4. Patch 1: processor

### 4.1 Threads: who runs where, who goes first

| Change | Why | Effect in our fork | Where |
|---|---|---|---|
| **Geometry on 3 threads** (2 from 12 threads on), the particle manager on 2 | elf08 is the program every frame waits for. Nine tenths of it is one loop over 850 to 950 things to draw. The list is cut, each part writes into blocks of its own, joined by the engine's own jumps. The cuts move until all parts take equally long | 2.6 → 1.2–1.4 → **0.66 ms** per thread | `spu_native.h` Halves, ParticleHalves; `beside.cpp` |
| **Room**: while visible surfaces, geometry or particles run, whoever sits on the other half of their core is sent away | elf08 took 2.25 ms alone, 3.4 to 3.9 beside a job, though other cores were idle | slowest stretch 141 → 151 fps | `room.cpp` |
| **The queue thread has a core of its own** (12+ threads) | in slow frames it worked without a pause | its work 4.98 → 3.97 ms | `room.cpp` |
| **Threads may return at once** when geometry is done, not with their next job | jobs of 0.2 ms took 3 to 13 because their thread was kept off idle cores | with the lock in 4.2: frames over 8 ms, 25 a run → 4 to 13 | `room.cpp` ~RoomHold |
| **The frame's own jobs come first** | the last particles stood in line behind 600 light probes, while 3 to 4 of 6 workers did ray casts nobody needed yet | frame 5.44–5.79 → 5.24–5.36 ms | `spurs.cpp` rays_wait, frame_begins, frame_tasks_done |
| **Idle physics threads help** with short jobs of the logic tick and the end of the frame | in a third of all ticks all six workers were busy and the main thread waited | 0.17 to 0.27 ms less from geometry to the next camera | `spurs.cpp` ring_helper, call_helper |
| **The main thread sleeps on the label** in place of looking every 30 us | each look gave the processor away, and it came back up to 1.1 ms late | in the test: awake 17 us after it is written (median) | `label_wait.cpp`, `runtime.cpp` |
| **"Havok PPU Thread" goes first** | any worker could take its processor for a whole time slice, with six tasks waiting for it | | `runtime.cpp` |
| **Few wake-ups**: two job workers and one task worker stay awake for 0.1 ms, and whoever finds more work wakes the next. Replaces your `few_wakes` (`KZ_KICK`) | geometry spent 1.4 to 1.75 ms a frame in Windows' wake calls, the particle manager 0.8 to 1 | | `spurs.cpp` kick, `threads.cpp` |

### 4.2 Physics

| Change | Why | Effect | Where |
|---|---|---|---|
| **6 tasks for a step instead of 4**, on threads of their own (16+ threads) | the main thread waited 6.3 ms for a step while most processors were idle | | `game_fixes.cpp` 80B880, 80B500, 80B298, 4FB978 |
| **A program that waits for a line stays awake** for up to 12 ms (12+ threads); plain stores count as a change too | it was put to sleep a millisecond at a time, and a step took 0.5 ms or else 2, 4 or 9 | a change is seen after 0.3 us, before 2,014 us | `spu.cpp` poll_line |
| **The lock with numbers**: nobody draws one while somebody holds it; if the owner loses its processor, those who wait raise its priority | whoever was next often had no processor, and five others waited awake | a step in a model on 2 processors: 119.97 → 1.52 ms | `spu.cpp` Number |
| **Waiting tasks go one step down in priority** | they kept the one that works off the processor | | `spu.cpp` stand_back |
| **Collisions are shared**: threads that wait work triangles out ahead; only results whose inputs match bit for bit are used | one body against 300 to 1000 triangles: one task worked 5.8 ms, five waited | 2.9 → 1.9 ms, longest recorded job | `spu_native.h` Triangles, known_call, SpuTrial; `shares.cpp` |
| **Long ray casts are shared** | a single job of 1.7 to 2.6 ms held up the whole frame | | `spu_native.h` Rays; `shares.cpp` |
| **A body that leaves the world** no longer searches the level's triangles for things to wake: the level cannot move, and the engine ignored the answer | one frame of 12 to 14 ms in every big fight | gone | `game_fixes.cpp` 4E7178, 856248 |

### 4.3 Engine functions

- **180 blocks of frame memory in place of 90** (`game_fixes.cpp` 450C0). In fights 0 to 10 of 90 were free and the particle manager looked up to 1055 times for one. It takes 22.5 MB outside the engine's budget.
- **The wait for the frame before moves** from the end of building a frame to where its memory is really written again (48AE8, 53DBB8). It was 0.8 to 3.9 ms of nothing per frame.
- **Animation jobs of the tick** get five workers instead of one (`spurs.cpp`, KZ_ANIM_SPUS).
- `gcm_time_ns` and the guest clocks without 64-bit divisions.

### 4.4 The SPU programs

All of it is code *inside the game module*. `tools/spurecomp` puts it in by the program's SHA-1 and address, in C++ (yours) and Python alike: 253 of 253 generated files are identical. Your `spu_native.cpp`, which replaced functions at run time, is therefore gone. The job loads stay.

| Program | 1.2.1 | patched | |
|---|---|---|---|
| elf01 collisions | 3324 us | 1772 us | **−47 %** |
| elf13 visible surfaces | 1409 | 588 | **−58 %** |
| wws05 light probe | 1.8 | 0.5 | **−72 %** |
| elf07 | 368 | 310 | −16 % |
| elf06 shadow maps | 547 | 470 | −14 % |
| elf19 sound mixer | 24.0 | 20.7 | −14 % |
| elf22 | 576 | 497 | −14 % |
| elf11 | 77 | 68 | −11 % |
| elf20 | 74 | 66 | −10 % |
| elf09 lights | 91 | 82 | −9 % |
| wws01 particles | 48.0 | 44.6 | −7 % |
| wws23 skinning | 140 | 132 | −5 % |
| elf21 | 227 | 219 | −4 % |
| elf04 physics tasks | 580 | 583 | 0 |
| wws04 ray casts | 268 | 278 | **+4 %** |

*us for each run, one thread, plain AVX2 flags, 81 recorded runs of 27 programs. The bytes written were the same as recorded in all 81. Programs not listed take about as long as before. elf08 (geometry) is missing because your version cannot be timed with this recording. Our skinning differs from the translated program in the last bit or two.*

- **Where yours is as good:** rays, trees (MOPP, k-d) and skinning. Ours replace them because they can be shared between threads, not because they are faster.
- **elf13:** docs/NATIVE.md says 8fd0 was not worth it. The gain comes from another place: eight portal volumes at once against each box (`Portals`).
- **elf01:** every function stored some 107 registers before each call. Three jumps to unknown places had switched the analysis off for the whole program; all three are proven tail calls now (`regflow.py`, HANDED).
- **Numbers in integer registers** (`spu_scalar.cpp`): one-word values live in host registers in 17 programs: elf04, 06, 07, 08, 09, 11, 13, 16, 19, 20, 21, 22 and wws00, 01, 04, 05, 23. This is where the smaller gains above come from.
- **Light probes** keep the mix of the four nearest points while the thing stands still.
- **Not in the table above:** AVX-512 shuffles for these programs on AMD Zen 4 and later (`zen4_spu` in `game_build.cpp`), and path counts for the compiler: ray casts −9 %, particle manager −7 %, collisions −5 %, geometry −4 %.

---

## 5. Patch 2: renderer

Queue thread per frame, five recordings of fights, 60 rounds each, five times by turns, no drawing:

| Recording | 1.2.1 | patched | |
|---|---|---|---|
| fight 1 | 7.53 ms | 6.61 ms | −12 % |
| fight 2 | 7.45 | 6.26 | −16 % |
| fight 3 | 7.63 | 6.15 | −19 % |
| quieter 1 | 3.53 | 2.89 | −18 % |
| quieter 2 | 3.47 | 2.74 | −21 % |

*A slow two-core cloud machine: only the percentages mean anything. Labels are not in these recordings, so 5.3 comes on top. Single switches differ by less than this machine's noise.*

| # | Change | Why | Effect in our fork |
|---|---|---|---|
| 5.1 | **Batches go off when the card is about to run dry**, else up to 512 draws are collected (`batch_wanted`) | at 100 draws each, 40 batches a frame, some 30 us of standstill at every seam | card: 1.2 → 0.03 ms at the seams |
| 5.2 | **Resizable BAR**: vertices, constants, indices written straight into the card's memory | the card copied 10 to 11 MB a frame before it could draw | with 5.1: card 4.6–5.7 → **3.2–3.4 ms** |
| 5.3 | **Late labels**: copies of vertices are due when a label is *stored*, not when the queue reaches it | the queue thread made 9 MB of copies itself at some 35 labels a frame | together with 5.5: 7.5 → 6.3 ms in a replay |
| 5.4 | **Commands in runs** (`backend_run`): plain packets straight from the command buffer | the time went to calls, not words | with 5.6: −7 % |
| 5.5 | **Vertices and indices once** for all draws that share them | most meshes are drawn into shadow maps, G-buffer and lamps | |
| 5.6 | **Render targets remembered** while their registers stay the same | looked up for each draw | |
| 5.7 | **Texture table**: the key takes in the level of detail, light probes have places of their own, entries are fetched ahead | all distances of a texture pushed each other out, 700 times a frame | with 5.8: −16 % |
| 5.8 | **Drawn pictures remembered** (`still_drawn`) | reading the depth ended the render pass each time: 40 to 50 passes a frame with one puff of smoke each | |
| 5.9 | **Descriptor sets are filled by the recorder** | 1 to 2 us each on the queue thread | |
| 5.10 | **A spare block of card memory** is taken ahead by another thread | no call into the driver for memory in the middle of a frame | |
| 5.11 | **The main thread no longer waits for a light's pixel count**; it reads the one from two frames ago | up to 1.8 ms in long frames | glare fades two frames later |
| 5.12 | **Recorder and shower go first** (priority) | a frame limiter waits awake in the present call; a ready picture lost its processor for up to 1 ms | frames shown over 0.6 ms late: 14–37 of 1,020 → none of 6,120 |

**Cost:** with 5.2 the card holds about 256 MB more, and the computer's memory 256 MB less. It is used only where at least 3 GB of the card are open to the processor.

**5.3 and 5.5 are the delicate ones.** A stale copy would show as a mesh in the wrong place. `ring_room` keeps enough of both rings untouched, and the new test scene *memory again* checks it: another thread overwrites vertices and indices as soon as the label allows it. With the one line in `deliver()` taken out, 56 of 64 meshes are missing; with it, none.

---

## 6. Defaults by processor

| Threads | What is on |
|---|---|
| 16 or more | all of it: geometry 3 threads, 6 physics tasks, 4 task workers, up to 4 helpers. `KZ_ASIDE` is 0 then (ray casts stay with the job workers) |
| 12 to 15 | geometry 2 threads, room, queue core, sharing, waiting awake; 4 physics tasks |
| fewer | as in 1.2.1, plus the faster programs, the order of jobs (Windows), the wake-ups, the label sleep, the lock and the whole renderer patch |
| Steam Deck (Linux) | as "fewer"; workers are woken one at a time. The code has guards for it, but this combination was never run on a Deck |

---

## 7. Switches

Set as environment variables. `0` = as before, unless it says otherwise.

| Patch 1 | |
|---|---|
| `KZ_HALVES` | threads for geometry: 0, 2, 3. 0 also takes the particle manager back to one |
| `KZ_ROOM`, `KZ_QUEUE_CORE` | cores for tasks; for the queue thread |
| `KZ_FRAME_FIRST`, `KZ_MORE_HELP`, `KZ_TICK_HELP` | order of jobs; helpers |
| `KZ_LABEL_SLEEP`, `KZ_LATE_WAIT` | the main thread's waits |
| `KZ_PHYSICS_TASKS` (4 to 6), `KZ_PHYSICS_FIRST` | physics; 4 = the engine's number |
| `KZ_SPU_AWAKE` (us), `KZ_STAND_BACK`, `KZ_NUMBERS` | waiting for a line, the lock |
| `KZ_SHARES`, `KZ_KNOWN_CALLS` | shared rays and collisions |
| `KZ_WAKE_SKIP`, `KZ_ANIM_SPUS` (1 = before), `KZ_BLOCKS` (90 = before) | engine functions |
| `KZ_LIGHTS_FIRST` | lights before the rest of geometry (4.5) |
| `KZ_ZEN4_SPU`, `KZ_ONE_WAKE` (Linux) | AVX-512; wake-ups |

| Patch 2 | |
|---|---|
| `KZ_DIRECT` | writes straight into the card's memory; 2 = on any card (tests) |
| `KZ_PIECE=100` | batches of 100 draws, as before |
| `KZ_LAZY_LABELS`, `KZ_INDEX_ONCE`, `KZ_VERTEX_ONCE` | late labels, shared copies |
| `KZ_DRAWN_KEPT`, `KZ_RUNS`, `KZ_SPARE`, `KZ_SHOW_FIRST` | 5.8, 5.4, 5.10, 5.12 |
| `KZ_REPORT_WAIT=1` | wait for pixel counts, as before |

**4.5, lights first:** the lights need only the list of visible ones, which geometry handed on at its very end. Now it does so first. If lights or shadows ever flicker, look here first.

---

## 8. What was checked, and what was not

**Checked on exactly these patches:**

- Both apply to a clean `v1.2.1`; every changed file compiles for Windows with and without `KZ_SPEED_LOG`; no function is missing at link time.
- `tests/spurs`: 69,213 and 65,340 checks (as many processors as there are, and 16), 0 failed.
- 81 recorded SPU runs: every byte written is the same as when they were recorded in the game.
- Renderer: 80 pictures (5 recordings, 4 settings: MSAA console, off, 2x and 4x, 720p and 1080p, post effects at 720 and 1440 lines, three shadow qualities, `KZ_DIRECT` and `KZ_PIECE`), **every pixel the same as 1.2.1**.
- `tests/rsx`: the same result as 1.2.1, also with each switch off. (8 checks fail for both on the software card used here.)
- Cores: 200,000 rounds, all three threads a core each, never the same. Label: 40,000 frames. Shared collisions: over 100,000 helpers who came too late, 0 wrong.

**Not checked:**

- **Never built as a whole Windows package and never played in this form.** What was played for weeks is our fork, 1.1.1 with the same code plus our graphics.
- Intel, processors with two kinds of cores, AMD and Intel graphics cards, Steam Deck.
- Multiplayer and skirmish.

**Run the tests:** `tests/native/{room,label,helpers,numbers}/run.sh` (need `pip install ziglang` and wine), `tests/spurs/run.sh`, `tests/rsx/run.sh`. `rsxreplay` has a new `--runs`: with `--still --loop N` it feeds a recording the way the game does.

---

## 9. Tried and dropped, to save you the time

| Idea | Result |
|---|---|
| A core kept free for geometry all the time | +2 % at most, the others missed it |
| All workers spin longer (`KZ_SPINS`) | slower |
| A thread of its own that wakes workers for geometry | nothing: that costs 25 us of its 3.4 ms |
| Conversion of indices on the recorder's thread | nothing |
| All planes at once in elf13's box tests | same results, 8 % slower |
| Integer registers for elf00, elf01, wws02, wws03 | slower or nothing |
| Register analysis for elf00, elf04, elf09, elf11, elf15, elf18, elf21, elf22, wws04 | slower or nothing |
| Path counts for wws01, wws05, elf20, elf00 | slower, left out of the profile |
| 8 virtual SPUs | the job manager and the priority tables have room for 6 |
| Holding frames just below the refresh rate | taken out, a limiter does it |

**Known and left:** physics steps of 4.5 to 6.9 ms, two or three in a fight, 3 to 5 ms of them on Havok's own thread. The logic tick (15 times a second) costs the main thread about 3 ms.

---

## 10. Renewing the SPU path counts

After changes to `tools/spurecomp` or `spu_native.h` the changed functions lose their counts, without a message. To make new ones: compile the generated programs with the Zen 4 flags and `-fprofile-generate`, run them in the replay over recorded jobs (`extras/spu-recorder`), weight each program alike, rename every function to the name clang-cl gives it, and keep only those whose hash is the same there.

Build numbers in comments ("build 147") are those of the fork.
