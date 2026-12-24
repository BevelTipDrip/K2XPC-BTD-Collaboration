# SPU threads and cellSpurs

Everything here was read out of the v1.00 code (recompiled SPU library code, the PPU half of the job manager, its debug strings) and then
run. "Not verified" is said where it applies.

| File | What |
|---|---|
| `runtime/include/kz/reservation.h` | reservations shared by PPU and SPU |
| `runtime/src/spu.h`, `spu.cpp` | one SPU: channels, MFC, events, mailboxes |
| `runtime/src/spurs.h`, `spurs.cpp` | SPURS kernel, scheduling, taskset policy, library functions |
| `runtime/src/spurs_sync.cpp` | PPU side of event flags and lock-free queues |
| `tests/spurs/run.sh [test]` | build and run the tests |
| `tests/spurs/mutate.py` | puts 13 deliberate errors into the runtime and expects the tests to notice |

## Decision: the original job manager runs, the kernel and the taskset policy are native
- **WWS job manager (policy0): recompiled original**, on a SPURS kernel context that we provide. It is the only policy module that the game
  adds as a workload. It is 2,900 instructions of hand-scheduled code with a command language, buffer sharing between jobs and
  a queue protocol in guest memory whose other half is recompiled engine code. A rewrite would have to reproduce all of that, including
  details that only show up as wrong pictures. It costs 0.3 us per small job including the PPU side, so there is nothing to gain either.
- The stated obstacle was interrupts "at any point while a job runs". In fact the module enables only one event, list stall-and-notify, and
  uses it as "everything I queued before this is done". Jobs bracket each group of MFC commands with `bid`/`bie`, so every critical section ends in a place where
  translated code can take an interrupt with all registers known. The handler saves what it uses, so it runs there as a nested program.
  DMA is synchronous here, so a late interrupt only means that the next job's data is fetched later, not that anything waits.
- **SPURS kernel and taskset policy: native.** Their code is in Sony's library, not in the executable. Only the structures and
  local store fields that game code touches are reproduced.
- **Job chains are not implemented**: the seven `cellSpurs*JobChain*` imports still stop the program by name. The one user is Speex voice
  chat (0x75E734: create, run, join in one function).

## Reservations
Every 128-byte line hashes to a 32-bit version word (65,536 of them). `lwarx`, `ldarx` and GETLLAR remember the version and the value; `stwcx.`,
`stdcx.` and PUTLLC lock the version word, which fails if it changed, compare memory with the remembered value, store, and
release it with the next version. Readers never write. There is no lock shared by unrelated lines.

- The version catches every conditional store to the line, including A-B-A, which a plain compare-and-swap does not.
- The comparison catches plain stores and DMA. PUTLLC compares all 128 bytes.
- PUTLLC writes only the 16-byte parts it changes, each with one compare-and-swap. If a plain PPU store lands between the comparison and the write, the store is
  treated as later than the PUTLLC and stays. Plain stores next to the changed words are never touched.
- Sleeping: a waiter sets a bit in the version word and sleeps on it (`WaitOnAddress`); the next conditional store wakes it.
- **Native code that does an atomic operation on memory an SPU may reserve must use `guest_cas32` or `line_update` (spu.h)**, otherwise
  a PUTLLC can succeed against it. `cellSyncMutex*` was changed for this.

Known races and differences, all from plain stores not being tracked:
1. A plain store that puts back the value that was there is not noticed (A-B-A with plain stores only).
2. A PUTLLC becomes visible to plain PPU loads in steps of 16 bytes, in ascending order. On the console the line changes at once. SPU reads (GETLLAR) and
   `lwarx` loops are not affected. The steps used to be 8 bytes, which was a real bug: the engine reads the 16-byte progress record of a job list entry by entry
   (0x3BD660), saw "job taken" without "SPU 3 is working on it", and freed the data of running animation jobs. Level loads crashed in half of the runs. Test: `handover`.
3. If a plain store and a PUTLLC change the same 32-bit word at the same moment, they are merged by halfword.
4. Lines that share a version word can make a conditional store fail for no reason. Both architectures allow that.
5. A plain store or DMA does not wake a sleeper. It is seen within 1 to 2 ms, by polling.

## SPU threads
- DMA happens inside the command. A tag group is complete unless one of its lists has stalled. Fenced, barriered and list commands behind a
  stalled list of the same tag are held back until channel 26 acknowledges it.
- Events: lock-line loss (0x400), list stall (2), decrementer (0x20), tag status (1, never raised). `rdch 0` spins for some 50 us, then sleeps.
  A GETLLAR loop on an unchanged line slows down after 64 rounds and sleeps in 1 ms steps after 1,024.
- The decrementer counts at 79.8 MHz, from the same clock as the PPU timebase.
- Mailboxes 28/30/29 carry `sys_spu_thread_send_event` (value below 0x40000000, answered in channel 29) and `throw_event` (0x40000000 and up, no
  answer): port in bits 24-29, data in bits 0-23 and in mailbox 28. Event flag requests (0x80000000 and up) are refused.
- PPU code can use system calls 181, 182 and 190 (write/read local store, write mailbox) on SPURS threads, which is how the engine's SPU printf
  service works. That service has not been run.
- Halts, `stopd`, bad DMA, unknown commands and channels, and access faults stop the program with the SPU program, address and, for
  assertion functions, the text in `$3`.
- `wrch 69` (elf08) does nothing. `KZ_SPU_LOG=1` logs every job and task.

## Kernel
One host thread per virtual SPU: 5 + 1 as the engine asks for, created when an instance gets its first workload. SPU numbers, counts and
contention mean what they mean on the console.

Guest structure `CellSpurs` (4 KB), only what code outside the library uses:

| Offset | Contents | Used by |
|---|---|---|
| 0x00 | u8 ready count[16] | policy0 and several jobs exchange their own byte with GETLLAR/PUTLLC |
| 0x70 | u16 signals, bit 15 = workload 0 | SPU code that wakes a task |
| 0x72 | u8 message to the system service, 0xFF = look at workload states | spursjob |
| 0x80 | u8 state[16]: 0 free, 1 preparing, 2 runnable, 3 shutting down, 4 removable | spursjob |
| 0xB0 | enabled workloads, bit 31 = workload 0 | spursjob |
| 0xB00 | 32 bytes per workload: u64 module, u64 argument, u32 size, u8 unique id, 3 pad, u8 priority[8] | event flag code (argument = taskset) |

Local store handed to a policy module or task: 0x1C0 {u64 spurs, u32 SPU number, u32 DMA tag 31}; 0x1D0 {u64 module, u32 unique id, u32 workload};
0x1E0 {u32 exit function, u32 select function}. Module at 0xA00, entry 0xA10, `$3` = 0x100, `$4` = u64 argument. Select with `$3` = 1 returns the
workload this SPU should run; a different one means "finish and exit". policy0 asks every 154 us and between jobs.

Scheduling, under a lock per instance:
- A policy module wants another SPU while its ready count is above its contention, or when it is signalled. With
  `cellSpursRequestIdleSpu` (the engine asks for 7) it may also use SPUs that nobody else needs, as long as its ready count is not 0.
- A taskset wants as many SPUs as it has runnable tasks, up to its maximum contention.
- Real demand first, then priority (1 highest, 15 lowest, 0 never), then the workload with the fewest SPUs, then round robin.
- At a poll an SPU leaves for a higher priority, or for a workload of equal priority that has at least two SPUs less.
- Idle workers spin about 10 us, then sleep. A ready count going up wakes all sleepers, anything else wakes one, which wakes the next if there is more work.
- **Contention is raised before a module starts and lowered after it left**, because the engine takes "ready count 0, then contention 0" as "all jobs are done".

- **A list that others feed is only done when they are** (issue 70): `cellSpursGetWorkloadInfo` reports contention 1 while a job list or task that has added jobs to this list still runs, because the engine empties the list after that answer.
  Seen: jm_particles adds to jm_gfx and jm_havok, the taskset's elf07 and elf08 add to jm_gfx. `KZ_FEED_WAIT=0` switches it off. STATUS.md, "Freeze when pausing fixed".

### Threads (measured on Corinth Sands, docs/STATUS.md)
The frame waits for one chain: draw commands, GPU, post effect jobs, flip. Beside it runs the engine's work for the next frame, which has to be ready when the queue gets there. On the console both share the SPUs.
- **Six SPUs instead of five** with 8 or more logical processors (5 with 6 or 7, 4 below). The engine's priority tables have entries for 6. Seven make the game hang while loading.
- **Post effects first**: `jm_post` runs at priority 1 instead of 8 (`KZ_POST_FIRST=0`: as the engine wants it). The other jobs belong to the next frame.
- **The sixth SPU** needs what the engine prepares once per SPU. So far one thing was found: the EDGE animation library keeps poses that do not fit into local store in main memory, 32 KB per SPU, and wws24 finds its area by the SPU number (table {size, address} at
  the start of the library's context, read at 0CC78). The engine sets up 5 (sub_35000), SPU 5 had {0, 0}. Nothing noticed until a blend needed more poses than fit, which is three for the exoskeleton's large skeleton: check at 0D680, every time. `spurs.cpp` now lets the
  two calls of the library (391F68, 3920E8) prepare 6, which is the most it takes. `KZ_SPUS=5` is the quick test whether a stop has to do with the sixth SPU.
- **Task workers**: up to six more threads (logical processors - 8; `KZ_TASK_WORKERS=n`) take all tasksets and the workload `jm_havok` (ray casts, 8 ms per frame). `jm_gfx` (skinning, particle geometry, light probes, 11 ms) goes there only with the post effects on the SPUs (`KZ_POST_GPU=0`), or with `KZ_ASIDE=2`.
  Tasks run for a millisecond and more without giving way. A workload belongs to one group of workers only, because the job manager wants SPU numbers that are unique within a workload. Tasks use no SPU
  number; of the job modules moved, none reads it from its context (checked in the code: wws00, 01, 04, 05, 23). The animation jobs (wws24) do, so `jm_anim` must stay; the particle jobs (wws02, 03) were not settled and stay too.
- Idle workers spin for a few us, then sleep. Longer was slower. So was every attempt to place threads: keeping these on the fast cores, moving the others to the slow ones, raising their priority.
- A DMA transfer into a line that an SPU sleeps on wakes it. The memory fence this needs is paid by the sleeper (`FlushProcessWriteBuffers`), not by every transfer.

Tools: `KZ_JOBSTATS=1` logs the time per job module and frame; `KZ_TIMELINE=flip` with `KZ_TIMELINE_FRAMES=n` records jobs, waits and GPU batches; `KZ_PROFILE_JOBS=1` and `KZ_PROFILE_PC=name` refine `KZ_PROFILE`; `KZ_SLOW=ms` logs what the
renderer did in slow frames; `KZ_FRAMES=file` writes the time of every flip; `KZ_FPS=240` measures without a limit.

## WWS job manager
The engine's names for the steps are in its trace strings (0xC1ACxx): reserve buffer set, use buffer, run job, store, free.

Workload data (128 bytes, then the job arrays); `kind` is 0 to 3, jobs use 3:

| Offset | Contents |
|---|---|
| 0x00 | policy module, its size, active kind, log2-like number of entries - 1, 16 bytes name |
| 0x20 + 4 * kind | number of entries |
| 0x30 + 4 * kind | address of the array |
| 0x40 + 16 * kind | u16 jobs announced by the PPU (written with `lwarx/stwcx.`), u16[7] progress of SPU 0 to 6, 0xFFFF = never took part |

1. The PPU writes a job entry with `ldarx/stdcx.` into the first free slot, raises the announced index, then calls `cellSpursReadyCountStore`.
   Entry: u4 kind, u12 length of the command list, u16 repeat count, u32 address of the command list.
2. An SPU reserves the workload line, takes the next entry, records its progress and fetches the command list.
3. When the list is empty it sets its ready count to 0, looks at the queue once more, restores the old count if something arrived in between, and otherwise
   finishes its jobs and exits.

Commands are 8 bytes; bits 41-43 hold the type:

| Type | Meaning | Fields |
|---|---|---|
| 1 | reserve buffer set | set 37-40, first 1 KB page of local store 24-31 (animation job: 0x10 code, 0x59 list header, 0x5B skeleton, 0x62 work), size of a buffer in KB 16-23, number of buffers 8-14 |
| 2 | use buffer: DMA into or out of a buffer | set 37-40, buffer 32-36, EA 4-31, size / 16 in 50-63, 47 input, 46 the EA is a transfer list of {size, EA} pairs, 45 kept: not loaded when the job before on this SPU named the same EA and size (for a transfer list its own address, whatever it names: STATUS.md, 19 December 2026), 44 not followed |
| 3 | release buffer sets | mask in the low word |
| 4 | one word kept with the job; its use was not followed | low word |
| 5 | run the job: set 37-40, buffer 32-36 hold the code | user data follows, 16-byte aligned |

A module is loaded at a 1 KB page; local store 0x1320 holds its address while it runs. `$3` points to the job context at 0x1330: +0 SPU number, +0x20
user data, +0x30 the job functions (0x1750 ff.), of which +0x3C allocates and +0x40 frees a DMA tag. Unused tags and buffers let the next
job load while one runs.

### What the jobs are
From the code references the engine registers (image, transferred size, name). This settles the names left open in SPU.md:

| | | | |
|---|---|---|---|
| wws00 Gfx.DecalUpdate | wws01 Gfx.Particles.VertexJob | wws02 Gfx.Particles.UpdateJob | wws03 Gfx.Particles.ManagerJob |
| wws04 Physics.Raycast | wws05 Gfx.LightProbes | wws06 Gfx.Post.Zero | wws07 Gfx.Post.GrainWeight |
| wws08 Gfx.Post.Downsample | wws09 Gfx.Post.Upsample | wws10 Gfx.Post.Add | wws11 Gfx.Post.Modulate |
| wws12 Gfx.Post.Blend | wws13 Gfx.Post.HBlur | wws14 Gfx.Post.VBlur | wws15 Gfx.Post.BloomCapture |
| wws16 Gfx.Post.BloomIntegrate | wws17 Gfx.Post.ILR | wws18 Gfx.Post.Vignette | wws19 Gfx.Post.MotionBlur |
| wws20 Gfx.Post.DepthOfField | wws21 Gfx.Post.DepthToFuzzy | wws22 Gfx.Post.Unlock | wws23 Anim.Skinning |
| wws24 Anim.EdgeAnim | wws27 Snd.Amadeus | elf19 Snd.NextSynth | elf20 Snd.Reverb |
| elf21 Snd.MP3.Stereo | elf22 Snd.MP3.Surround | | |

Tasks: elf00 hkpIntegrate, elf01 hkpCollide, elf02 hkpCollisionQuery, elf04 KdTreeSpu, elf05 edgezlib_inflate_task, elf06 BuildShadowMapSpu
(Gfx.PB.ShadowMap), elf07 ForwardRenderingSPU (Gfx.PB.Forward), elf08 GeometryRenderingSPU (Gfx.PB.Geometry), elf09 **DeferredRenderingLightsSPU**
(Gfx.PB.Lights), elf11 DeferredRenderingSPU (Gfx.PB.DeferredSchedule), elf12 PSGKDTreeSPU, elf13 PortalZonesSPU, elf14 SPUCover,
elf15 AIThreatPredictionSpu, elf16 AITerrainReappearanceWaypointsSpu, elf17 AIObstaclesSpu, elf18 SPUAILineOfFire. elf03 and elf10 have no
registration that was found.

**Declared sizes that run past the next image** (wws01, 02, 03, 19, 20, 23): the header counts scratch memory. The size the engine transfers is smaller
(for example wws01: header 0x17980, transferred 0x4730, recompiled image 0x4780) and never reaches the next image in any of them. The recompiled images are complete.

## DeferredRenderingLightsSPU builds command buffers
elf09 is a task, not a job. It contains 23 RSX method headers as constants (begin/end, transform constants and program, shader control, blend, stencil,
colour mask, depth, texture cache invalidate, semaphore). The shadow map, forward and geometry tasks, all registered as `Gfx.PB.*`,
have practically the same set, which is a shared push buffer writer; physics, AI and post effect programs have none. Its DMA input is almost only 128-byte
records, with no transfer loop over an image. So it does not shade pixels: GRAPHICS.md section 4 is right for this program. This is a static finding; the task
has not been run. elf11 (DeferredRenderingSPU) has no RSX methods and is registered as the scheduler of these tasks.
The `Gfx.Post.*` jobs are the ones that work on pixels.

## Tasksets and tasks
`CellSpursTaskset`: six 128-bit sets, task 0 = most significant bit: 0x00 running, 0x10 ready, 0x20 pending ready (just created), 0x30 enabled, 0x40 signalled,
0x50 waiting; 0x60 u64 spurs, 0x68 u64 argument, 0x74 u32 workload; from 0x80, 0x30 bytes per task: 16 bytes argument, u64 ELF, u64 context save area with
the number of saved 2 KB blocks in the low bits, 16 bytes local store pattern. SPU programs create tasks and send signals by changing these sets
and then setting the workload's signal bit.

Local store of a task: 0x2780 the 0x30-byte description, 0x27B8 u64 taskset, 0x27C4 system call address, 0x27D4 task id, 0x2FB8 = 0x2700, 0x2FD0 exit code.
`$3` = argument, `$4` = {u64 taskset argument, u64 spurs}. System call number in `$3`: 0 exit, 1 yield, 2 wait for a signal, 3 poll (bit 0: another task of this set can run,
bit 1: another workload should run). Call 4 (workload flag) stops the program.

- Most engine tasks have no context save area, so they run to completion: they use the worker's own local store and stack.
- A task with a context save area can wait. It gets its own local store and host fiber, so switching copies nothing. **Its context save area is never written.**
- A task becomes visible as waiting only after its fiber has been left. A signal that comes earlier is kept in the signalled set.
- `cellSpursCreateTask` returns AGAIN when 128 tasks exist; the engine retries in a loop.
- Exit code containers get {code, 1}. The game imports no function that reads them, so the real layout is not known.

## Event flags and queues
Layouts are in `spurs_sync.cpp`. Event flags are set by SPU code only. A waiting PPU thread is woken through an SPU port, which here counts up a native semaphore.
The lock-free queue is implemented for the directions PPU to SPU (EDGE zlib) and SPU to SPU; others stop the program. Elements are at index modulo depth, counters run modulo twice
the depth, sleeping consumers are kept in a 15-entry ring.

## Tests
`tests/spurs/run.sh`, 7 s, 4,100 checks:

| Test | What |
|---|---|
| rules | which stores break which reservations, A-B-A, PUTLLUC |
| atomics | 3 PPU-style and 3 SPU threads and 2 plain-store threads on one line: no update lost |
| handover | a job is never seen as done while its SPU has only just taken it |
| dma | sizes, lists, low address bits, stall, held-back commands, events |
| lockline | wake-up time and idle CPU of a thread that waits for a lost reservation |
| inflate | Python deflate data through the real EDGE PPU library, queue, event flag and elf05 tasks; 48 streams compared byte by byte; then 55,000 single elements that race with consumers going to sleep |
| jobs | 60,000 wws22 jobs on 3 job lists, built and queued by the engine's own code, run by policy0; restart and shutdown of the lists |
| mixed | 600,000 jobs and 1,440 streams compete for 3 SPUs |

Measured on an i7-13700KF: wake-up after a conditional store about 30 us, after a plain store 1 ms; 0 ms CPU per second with idle workers.

Not covered: rendering, physics, animation and audio jobs with real data; tasks created by SPU code; list DMA of the post effect jobs inside a job; buffer
sharing between jobs; the printf service; shutdown while tasks are running. With `KZ_SPUS=6` only the mixed test was run.

## Open
- Does lv2 start PPU threads with VSCR[NJ] = 1 (denormals flushed in vector operations)? The executable contains no `mfvscr` or `mtvscr`, so it neither
  sets nor reveals the mode. Our vector code has to pick one; this needs a source outside the game.
- The command constant 1 in elf07, elf08 and elf09 (SPU.md) would stop the program here if it is ever issued.
