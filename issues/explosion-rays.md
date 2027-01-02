---
id: explosion-rays
kind: issue
title: "An explosion casts ten times the rays: half a second to one and a half of 7 to 10 ms frames"
state: done
priority: high
opened: 2026-12-26
updated: 2027-01-02
cards:
  - "[[ray-memory]]"
  - "[[ray-split]]"
  - "[[particles-half]]"
  - "[[rays-native]]"
issues:
  - "[[drop-in-long-play]]"
  - "[[spu-work-on-the-gpu]]"
docs:
  - data/explosions-2026-12-26.txt
  - data/physics-native-2026-12-26.txt
  - data/native-physics-and-player-build-2026-12-26.txt
---
## Now (2027-01-02): done

With the ray casts, the collision tree and the physics as native programs ([[raycast-native]], [[kdtree-native]], [[physics-native]]) the canisters' explosion missed 50 refreshes on the Steam Deck at 60 before, then 2, then 0 (one run; [[deck-pacing]]).
On this PC 0.2.0: 1 % / 0.1 % low 237.0 / 236.1, longest frame 4.4 ms ([release 0.2.0](../docs/data/release-0.2.0-2027-01-01.txt), part 2).
Left over: the main thread still waits for the physics some 1 ms, 30 times a second: [[deck-battle]]. Collecting a physics step one frame later (below, "Next", 1) was never looked at. Six cores were not measured again.

## Before (2026-12-26)

The user, after 12 minutes with the pile gone: "When blowing the canisters, the explosion still makes massive massive set of spikes." and "they were out of view when it happened, and the spikes still showed up".

- **Found** ([data](../docs/data/explosions-2026-12-26.txt)): in all three explosions of the recording the ray jobs go from some 100 to **1,220 rays a frame** and the SPU work from 6 to 7 to **27 to 32 worker-ms**; the main thread waits up to 2.7 ms a frame for the jobs. The card has no more to do.
- Each piece of debris looks for collisions with a ray of its own, seen or not. [[ray-memory]] answers 33 to 41 % of them, 60 % in quiet play. Why less: not looked at (new particles have no way yet; fast ones leave the centimetre round it).
- Of what an explosion adds 71 % are the ray casts (wws04 0.7 to 9.1 worker-ms), 16 % the particles' update, 10 % their vertices.
- **[[rays-native]]: a ray in 8 us, not 20.** The canisters: 30 and 22 frames over 6.2 ms without it, none with it; six cores 98 to 29. In `work` (4e75ada), played by the user and on since then.
- **[[rays-physics]]**: the same two functions in elf04, for the rays of the sounds, the game's logic and the physics: 25 to 11 us a ray. In `work` (120e2a8) and in the play command since the evening of 2026-12-26.
- **Still there: a block of spikes** (the user, 2026-12-26, evening, watching the runs: "the .1% lows drop fairly far below the average, and there appears to be a big "block" of spikes in a row"). In the 3 s after the explosion 19 to 27 of some 710
  present calls take over 4.7 ms, 1 % low 188 to 190, 0.1 % low 159 to 176 fps, against 219 and about 207 before it ([data](../docs/data/native-physics-and-player-build-2026-12-26.txt), I). 83 to 89 % of them come after a physics step or a logic tick. Count frames
  over 4.7 ms, not over 6.2: I had called this "at most one long frame".
- **The physics itself cheaper** (the user: "Havok performs well on the average PC, so the overhead from the SPU translation here is really eating into any headroom"): [[collide-native]] and [[mesh-triangle]] ([data](../docs/data/physics-native-2026-12-26.txt)).
  With both the collision program needs 22 % less time and a step 1.24 ms of waiting, not 1.45; six cores: 1 % low in the explosion 148 to 158. In `work` and in the play command. Then the translation itself: [[regflow-tail-calls]], 335 to 210 worker-ms in all,
  the wait 1.05 ms. The two functions for the pairs (043F0, 15688) are not worth it: their time is spread out and lies in transfers.
- **The same kind of cost in the particles:** [[regflow-interrupts]], 13 to 16 % off their update, 31 % off their feeder, in every frame. In `work` and in the play build. On paper (2026-12-27): elf08 copies few registers at its calls (8 out, 6 in), so its time lies elsewhere, to be sampled; wws04 stores 48 at each of its 29 calls through pointers and would need 20
  if what those functions read were known.
- **Most of an explosion's SPU work is still the particles':** rays 28 %, update 17 %, vertices 9 %, physics 7 to 8 %.

## Next

1. **What is left of an explosion on eight cores: found, and not cheap** ([data](../docs/data/native-physics-and-player-build-2026-12-26.txt), F to H). None to five frames of 6 to 8 ms, when the main thread waits for a physics step: Havok's collision
   program (`elf01`) computes on four workers for 1.5 to 2 ms, in the worst steps one of them alone for longer. Real work, spread over some 90 functions; the largest (23878) has 19 %, natively some 0.2 ms a step [computed].
   [[physics-tasks]] (six workers) makes it worse. In ordinary play the program has 0.2 worker-ms a frame. **Idea, not looked at yet:** do not wait for the step in the frame that starts it; collect it in the next one or before the next piece of the
   tick ([[tick-spread]] leaves 16 ms between them). To find out first: what reads Havok's world in between.
2. Six cores still have 29 long frames: what is left in a ray (the triangle, the thing's frame, the job round it), then the update (wws02).

## The small spikes of the same session: open

The user: "Where do you get "did not reach the screen" from? RTSS as I have it set up is measuring present". Right: **the present calls are uneven**, 4.9 and 3.5 ms among 4.2. Each still makes its time (called at least 1.7 ms early, released evenly, one refresh a frame, even).
But the game's own step of time is as uneven as the calls (42 % off by some 0.66 ms), and everything that moves goes by it: up to 0.8 ms wrong in an evenly shown picture. ([Data](../docs/data/explosions-2026-12-26.txt), I.) To find: what makes the main thread begin a frame 0.66 ms early or late
when there is little to do. [[even-pace]] gives the game an even step, as far as known.

## Timeline

- 2027-01-02: closed, in a review of all notes.
