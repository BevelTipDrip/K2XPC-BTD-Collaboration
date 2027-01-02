---
id: giant-ticks
kind: issue
title: "In a fight, single logic ticks compute for 10 to 17 ms and make one frame of 15 to 20 ms each"
state: in progress
priority: high
opened: 2026-12-27
updated: 2027-01-02
cards:
  - "[[script-refs]]"
  - "[[tick-spread]]"
  - "[[newest-count]]"
  - "[[soldiers-apart]]"
  - "[[sounds-in-turns]]"
issues:
  - "[[occlusion-query-latency]]"
---
# Giant logic ticks

## Now (2027-01-02): the soldiers start later, on by itself; what is left is the tick and the frames after it

- **[[soldiers-apart]] is on by itself since c0caa59** and in the user's versions on the PC and the Deck since 00:58. Their word on it is not written down yet. At the bridge on the Deck, in turns within two runs: 32 missed refreshes to 9
  ([data](../docs/data/bridge-main-thread-2027-01-01.txt), 24). The AI soldiers' thinking (some 5 ms, 15 times a second) starts 28 ms after the tick, when the frames have room; cut in pieces at once after the tick it showed no gain (22, 23).
- **The sounds in turns are built ([[sounds-in-turns]]) and off:** 0.65 to 0.31 ms a frame on the Deck. Nobody has listened yet.
- **What is left, measured:** the misses come mostly from a main thread with 3 to 6 ms more to do than usual in three frames (18). The tick itself takes 7.5 ms on the Deck (2.2 to 2.6 on the PC), 5.8 of it the update of all objects (6).
- **Ways left for the tick, none begun:** the objects in two halves over two frames (the blend between two states has to know each object's own time); objects on two threads (they share lists and the script engine without locks);
  the tick in the slack at the end of the frame before ("Next", below).
- **To be shown yet for the soldiers:** that nobody reads what a soldier decided before the next tick is inferred; a soldier who is deleted for good meanwhile was not tested.

## Before (2027-01-01): on the Deck every tick is a giant one

At the bridge a tick takes 7.5 ms there (2.2 to 2.6 on the PC), beside 7 ms of ordinary work in the same frame of 11.1: 94 % of the frames over 20 ms have one ([data](../docs/data/bridge-main-thread-2027-01-01.txt), 5 and 6). 5.8 of it is the
update of all objects, 3.1 of that the soldiers. 94 % is the game's own code, spread over many functions, and what holds this thread up on the Deck is data that is not in the cache (0.56 instructions a clock).
AUTO is already 2 frames ahead there. **Ruled out by measuring (data, 7): fetching data before an object's turn.** The waiting is in 535 functions and on hundreds of pages, no place has more than 3.7 %. And the ticks are 15 % of the thread's work, the ordinary frame 85 %: what makes
that cheaper counts 90 times a second. The ordinary frame by parts is measured (data, 8). **Proposed, asked 2027-01-01 (built since: [[sounds-in-turns]]): the sounds in turns**, each running one every third frame with the time of all three, new ones at once: 1.2 ms in every frame now, 30 times a second on the console ([[sound-rays]] does that for their rays). After it: the second part of the logic, some 5 ms in one frame after each tick. Ways left for the tick: (2) the objects in two halves over two frames, which needs the blend between two states to
know each object's own time; (3) objects beside each other on two threads: they share the engine's lists and its script engine without locks.

**2027-01-01, night: the second part is one loop over a list** (data, 19): B8A658, 4.3 of its 4.9 ms, entry by entry, each with the tick's time and a step of 1/15 s. Proposed: cut it between entries and do a few in each frame until the next tick is due, which first does what is
left. Not less work, but 5 ms in one frame become about 1 in each of five. **It is the minds of the AI soldiers** (data, 20): what each perceives, his new plan (a third of them at each tick), carrying it out, walking. **Measured (data, 21): 25 soldiers, none takes long, so it can be cut: in three pieces 1.6 ms for 4.5, in five 1.1.** 16 of 20 missed refreshes came after it, where chance would be 10.
**Built: [[soldiers-apart]].** At once after the tick no gain shown on the Deck: cut in two it still lies in the full frames right after the tick. **Later, 28 ms after the tick, it does (data, 24): 32 missed refreshes to 9, in turns within two runs.** On by itself since c0caa59. The order, the engine's own: the tick; the soldiers in as many frames as there are before the two physics steps; then the physics steps, as now each in a frame of its own; what is left when the next tick is due comes before it. At 90 fps three pieces, at 237 more, at 60 and below one, as now. The deletion and the queue
after the loop (564450, 62A7A0) stay behind the last soldier. To be forced in a test: a soldier who goes or comes while the list is half done. The missed refreshes that are left come mostly from a main thread with 3 to 6 ms more to do than usual in three frames (data, 18).

## Before (2026-12-27)

- **Found** in three sessions of the user (second level, machine gun against a building with soldiers) and in one replay of that route (`tk-check`, 05:24): about once a minute a logic tick
  (`sub_253FB8`, on the main thread) takes 10.5 to 17.3 ms instead of 2.2 to 2.6, without waiting for anything. The frame it falls into takes 14 to 16 ms.
- Around these the ordinary ticks are longer too, and those of 5 to 8 ms each make a frame of 5.5 to 8 ms: a wave in the frame-time graph.
- KZ_TICK_SPREAD does not help: it spreads the parts after the tick (second part, physics steps), not the tick itself.

**Two causes, both from samples inside the ticks (`KZ_TICK_STACKS`, test version):**

1. **The long ticks (5 to 13 ms; 16 of them, 5.8 ms on average against 2.6): 1.4 of the 3.2 ms more are one small loop, `sub_3F20A8`.** For every game object that is deleted (`sub_55A380`, by 55DDB0, 13CE70,
   870E0) the engine walks through the whole list of userdata objects of its script engine (Lua 5.1.1; from global_State.mainthread on), to put another pointer (mostly 0) into those that name the deleted object:
   type 7, length 8, the word C0FFEE after the pointer. In a fight many objects go in one tick, and each walks the list again. Only `sub_3F2008` and `sub_3F21F8` make such userdata.
2. **The giant one (13.8 ms): 7.1 ms in `sub_381A78`,** which works through a list (its loop at 381DD0): four times in a row the same 1.5 to 3 ms, making something (37BE68) and putting its parts into Havok's world with a
   search for what they touch (37C3D0, 6ABD98, 4E7178, 8BA958, 91EEC8). [Inferred: four soldiers who appear in one tick.]

**All frames over 4.5 ms** ([data](../docs/data/all-long-frames-2026-12-27.txt), the user's idea): six in ten are jitter around the limiter, away from ticks, without more work, their neighbours shorter by the same. What is
really lost comes within 13 ms after a tick. There the main thread has no slack left, and after the tick the draw lists come one after the other on the critical path: visibility (elf13) 1.1 ms, shadow lists 0.7, the rest 0.5.
In ordinary frames the main thread stands still for 1.5 to 2.9 ms at the end, waiting for the frame before.

**The chain of draw lists after a tick** (2026-12-27): the visibility runs are shorter ([[quality-keep]], [[views-shared]]), the whole chain 2.2 to 1.9 ms. Now it ends with one job of elf06, the shadow lists, 0.7 to 0.8 ms on one worker.

## Next

0. Done ([[shadow-parts]]): the shadow lists (elf06) in parts, as [[list-halves]] does with the geometry's.

0. Noted for later (the user, 2026-12-27: "Let's note the idea, we can look into it later."): do the tick in that slack, at the end of the frame before, instead of at the start of the next one. Without the extra frame of delay of KZ_FRAMES_AHEAD=2. To find out first: whether the scheduler (sub_2578D0) can be
   called there, and what reads the time and the input in between.

1. For 1: done, [[script-refs]]: ticks in which something is deleted 4.3 to 3.6 ms on average.
2. For 2: read 381A78 further: can the list be worked off one a tick (67 ms apart), as the engine does with a list that is full? That changes when somebody appears, by up to 0.2 s: ask the user first. Or make the search cheaper.

## Evidence

`docs/data/machine-gun-2026-12-27.txt`, the last two parts; samples `captures/stacks/tk-check-ticks.txt` (not in git), read with `tools/k2xticks.py`.

## Timeline

- 2027-01-02: the user after 10 to 15 minutes on the Deck with the soldiers thinking later: "nothing stood out to me."
- 2026-12-27, evening: the user turned RTSS's limit off for a measurement: [[views-shared]] and [[shadow-parts]] together bring 23 to 28 fps in the 1 % low on 8 cores two frames ahead, 2 to 10 on six cores, nothing one frame ahead. Two crashes on the way, cause found and corrected ([[shadow-parts]]). Both wait for the user's go for `work`.
- 2026-12-27: the user on sending it: "They looked correct to me, but maybe we should submit this script fix and the light fix together in another smaller" pull request. Branch `pr/two-waits` on 1.1.2 (this PC only).
- 2026-12-27: found in the recording of the user's session at 05:08, after [[newest-count]] had taken the wait for pixel counts away.
- 2026-12-27: the first run of the test version (replay of the user's route) has 16 long ticks and a giant one; both causes read from it.
- 2027-01-01, night, to 2027-01-02: the tick and the second part read by parts; the soldiers cut, then started later.
