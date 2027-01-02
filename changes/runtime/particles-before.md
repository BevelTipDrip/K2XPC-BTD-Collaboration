---
id: particles-before
title: "KZ_PARTICLES_BEFORE: the draw lists read the particles of the update before, so nobody waits for this one"
digest: "Off since f495187: some 5 % more processor work on the Deck, no gain on the PC. If on: carry requests of kind 4 out before anything is taken out."
chapter: waits
plain: "The draw lists waited until this frame's particles were worked out. Now they show the previous state, from a copy of just the bytes that the update overwrites."
gain: "nothing alone (the same wait was hidden behind the decals'); on the Deck it costs 5 % of the processor work: off since 2027-01-01"
area: runtime
status: active
default: off
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/before.cpp
  - runtime/src/before.h
  - runtime/src/particles.cpp
  - runtime/src/spu.cpp
  - runtime/src/spurs.cpp
symbols:
  - strike_out
  - carry_out
  - sub_004DFDF0
  - sub_004E0E00
  - sub_00050580
settings:
  - KZ_PARTICLES_BEFORE
tests: []
docs:
  - data/hzb-2026-12-25.txt
  - data/particles-before-2026-12-24.txt
  - data/particle-crash-2026-12-31.txt
  - data/bridge-main-thread-2027-01-01.txt
issues:
  - "[[main-thread-waits]]"
  - "[[cpu-one-frame-ahead]]"
  - "[[spu-work-on-the-gpu]]"
depends_on: []
related:
  - "[[decals-first]]"
  - "[[particles-late]]"
  - "[[particle-feeders]]"
  - "[[frame-ahead]]"
  - "[[frames-ahead]]"
  - "[[idle-looks]]"
checked: 2027-01-02
---
## What it does

**Off in our builds since f495187 (2027-01-01).** The public release 0.2.0 still has it on.

In `work` since 2026-12-24, 03:05 (commit e0802d6, with [[decals-first]]). The test of the overlap with the next frame is on branch `feature/particles-before` only (0ffe9ae).

`KZ_PARTICLES_BEFORE=1, 2 or 3`: the draw lists start without waiting for the particle update and show the particles as the update before left them. The update is finished when the lists are done
(sub_50580), not before them (sub_4E0E00 at 2770A0). The three differ in what the game's logic waits for at its start (257974): the lists too, the last job, nothing.

**The copy** (`before.cpp`): before a program of the update (wws01, wws02, wws03) writes a byte of scene data for the first time in an update, the old byte is kept. The programs of the draw lists (elf13, 11,
07, 08, 09, 06) read memory first, then look whether bytes of it are kept, and take those. What they write goes to memory and to what is kept.

## Invariants

- **Bytes, not lines.** The main thread and others write to the same lines of 128 bytes. With whole lines kept, elf07 and elf08 read old parts of new objects and died within seconds.
- **Only from 21A00000 up.** Below are job lists, counters and the ring with each frame's vertices and commands: everybody must see those as they are.
- Of the atomic reads only elf13's get what is kept; elf07's and elf08's are counters shared with the update.
- **The number at +18** of a system's scene object (64 bytes, read by elf13) says which update did it last; elf13 leaves out what is not of this frame. Without `stamp()` **no particle is drawn at all**.
- **The vertices' blocks** (90 of 256 KB, table at +301A8 of the manager) are free when the card has passed the frame in +301BC. Vertices drawn a frame later need that number one higher, or they are written over after
  two updates while the card still draws them.
- sub_4E0E00 frees what the lists may read: only after sub_50580's wait.
- **The queue of requests** (96 bytes each from +160 of the manager, number at +30160): the update's jobs fill it, sub_4E0E00 works through it, and with this switch the logic runs in between. A system taken out then (sub_4DFDF0) is
  freed at once, so `strike_out` first voids what is asked about it. Kinds: 0, 1, 4, 6, 8 name the system at +16; **5 names a block**, whose +20 is the system; 7 a child at +20 leaving the system at +16 (then the parent's list, +548,
  has to lose it too); 2 frees something and 3 gives back a reference, so those must stay.

## Interactions

- [[list-transfers]] and [[particles-half]] do something only with it. If it is on again, [[decals-first]] has to be on, too: the two waits hide each other.
- [[particle-feeders]] had already taken most of the wait away: that is why nothing is left to win.
- Every transfer of these programs goes through the runtime (`c.mem` null), which costs them time.
- With [[frame-ahead]] neither the number at +18 nor the blocks' frame need a change: there the lists show their own frame's particles, and what is kept is of the next update.

## Evidence

**2027-01-01, on the Deck it costs more than it gives** ([data, part 14](../../docs/data/bridge-main-thread-2027-01-01.txt); the bridge fight at 90, one run each, same build): off 42.3 ms of processor time a frame, on 45.3, of it
1.3 in `before.cpp`; missed refreshes 9 in a minute, and 39 to 140 in the seven runs of that evening with it on. The main thread waits 3.05 ms a frame, 2.63 with it. On the PC without a limit no difference (the card is the limit there).
Repeated the same evening (part 15): with `KZ_SPINS=10` ([[idle-looks]]) too 41.4 ms and 12 missed, as it is 44.9 and 40. Off also takes [[particles-half]] away, which needs it and works from 111 fps on only; that is no loss any more (part 16).
**Off in our builds since f495187** (feature/particles-each-frame; the user: "Yes, you can do all of that, the deck is awake."). The code stays behind its switch. With the new defaults 43.4 ms and 35 missed
(part 17): in processor cycles some 5 % less work, not 3.5 ms; missed 9, 12, 35 and 20 without it, 39 to 140 in eight runs with it.

**On 1.1.0:** see [[decals-first]]. Lines kept in an update at the second level: middle 2,552, 99 % below 3,343, most 6,370 of 65,536 (22,744 frames, run hv-rec). There a full pool no longer stops the game: what does not fit is seen as it is.
**With [[decals-first]] (2026-12-24, 03:03):** smoky view 4.5 to 4.2 ms, the main thread waits 2.3 ms a frame for the command side instead of for particles and decals; numbers there. What follows is the switch alone.

All in [the data](../../docs/data/particles-before-2026-12-24.txt); 12 seconds a view, one run each, before the limiter.

- **Smoky view:** middle frame 5.40, 5.45 and 5.34 ms with it, 5.24 to 5.43 in four runs without; 1 % low 138, 139 and 143 fps, 144 to 151 without. Light view: no difference (the limiter's 237 fps, 1 % low 210 and 212).
- **Why (measured):** without it the main thread waits 0.20 ms a frame for the update (0.13 with it). The lists end later instead: 3.49 ms after their start, not 3.12 (elf08 2.48 ms, not 2.25).
- **Picture:** particles there, draws as without it (1,623 and 1,635; 1,681 without), no flashing (k2xflash.py). Seen in one place only, by pictures; not played.
- **The overlap with the next frame** (`KZ_FRAME_AHEAD=1` on 0ffe9ae: the lines that others change are learned for 400 frames, then kept): about 1,900 frames instead of 163, then elf08 reads address 0. The main thread did
  1.61 ms beside the lists and **still waited 2.52 ms for them**; about 5.1 ms a frame, 5.26 without, but its long ones longer (p99 8.6 ms in the last 300 frames, 6.6 to 7.0 without).
- **The cores are full:** the game keeps 9.9 processor threads busy on average, the same in both views, on 8 cores: two at 0.97 (by their load the main thread and the queue, which spin while they wait; the sampler
  had no names), 13 more at 0.3 to 0.9, the SPU workers among them.

## History and pitfalls

- **2026-12-31: a second crash of this switch, found, forced and mended** (e76a28c, in the releases from 0.1.1 on, and in the user's versions on PC and Deck since 2026-12-31, 02:15; [data](../../docs/data/particle-crash-2026-12-31.txt)). The user on the Deck, in the cut scene after the tank battle. A request of kind 4 is about something that moves a system's particles (class FA9074), not about the system, so strike_out did not know it, and it goes with its system. Now it is carried out as soon as the jobs are done. **Release 0.1.0 has the fault, and so has upstream's pull request 152** (the switch is on by itself there).
- **2026-12-25: a crash since the first day of this switch, found and closed** (3649cfb). The game ended in sub_4DE7D8 once in 138 runs: a request about a system that was gone. Forced on purpose the game ends after 2 to 8 systems,
  with the fix 150 to 200 go through ([data](../../docs/data/hzb-2026-12-25.txt)). In ordinary play the logic hardly ever does it (0 of 400 while shooting); the log says so when it does ("the game took out particle system").
  **A rare crash is proven by forcing its cause, not by runs without it:** two explanations before this one fitted the stack as well.
- **2026-12-24, 03:05, no longer rejected.** "The wait it removes is 0.2 ms" was half of the truth: 0.94 ms more were spent waiting for the decals, which ended with the same particle update, and the recorder did not see that wait.
  Two waits that end together: removing one moves the time to the other. Look for that before rejecting.
- **2026-12-24, 01:20, withdrawn:** that full cores are the reason. With 5 worker-ms less a frame ([[skin-native]]) the lists take as long as before. 9.9 busy threads is what was measured, not what it means.
- 2026-12-24: built, run, rejected. I had taken the wait for the update to be about 1 ms a frame; that was its length, from before the main thread's own work beside it is taken off. Measure a wait before building for it.
- **A gain that was none:** the first version that did not crash was 0.3 ms faster because all particles were missing. The user saw it as well: "From what I can see in the run that was just on screen, the effects are
  actually gone." k2xflash.py now compares the number of draws with the first run named.
- [[particles-late]] flashed for the reason found here: elf13 saw the number at +18 of this frame or of the last, as it happened.
- For a next try at the overlap: the lists read 12,000 to 19,000 lines a frame; others change 530 to 730 of them before the next lists start, nearly always the same ones (1.2 a frame are new). A list learned once is not enough.
