---
id: deck-battle
kind: issue
title: "Steam Deck: in the tank battle single frames take 30 to 42 ms, and the processor is the limit"
state: in progress
priority: high
opened: 2026-12-31
updated: 2027-01-02
cards:
  - "[[less-spinning]]"
  - "[[draw-records]]"
  - "[[physics-lock]]"
  - "[[early-block-labels]]"
  - "[[reader-rests]]"
  - "[[soldiers-apart]]"
  - "[[particles-before]]"
issues:
  - "[[deck-pacing]]"
  - "[[first-release]]"
docs:
  - data/deck-cpu-2026-12-31.txt
  - data/deck-battle-2026-12-31.txt
  - data/long-ticks-2026-12-31.txt
  - data/particle-crash-2026-12-31.txt
  - data/bridge-main-thread-2027-01-01.txt
---
## Now (2027-01-02): at 90 Hz the bridge is the hard place, and the processor's work decides

- **The Deck is at its limit of power at the bridge** (14.3 to 14.7 W), so the work of all threads counts: what the processor saves, the card gets as clock ([data](../docs/data/bridge-main-thread-2027-01-01.txt), 9).
  The user: "I think we should keep looking at the items on the CPU side, which will let the GPU clock higher".
- **Done since 0.2.0, all in the user's version since 2027-01-02, 00:58:** [[physics-lock]], [[early-block-labels]] (waiting for command memory on the Deck 0.45 to 0.12 ms a frame), [[reader-rests]] (that thread 5.1 to 2.2 ms a frame),
  particles in every frame without older ones (some 5 % less processor work, [[spu-work-on-the-gpu]]), [[soldiers-apart]] (32 missed refreshes to 9, in turns). All threads: 48 ms a frame on the evening of 2027-01-01, 43.4 with the new defaults (data, 10 and 17).
- **Missed refreshes of single runs do not tell versions apart**, so "85 and 180 to 38 and 39" for the block labels (data, 4) is no proof: later runs with them missed 39 to 140 (data, 9 and 14). How to compare: [test-scenes](../docs/test-scenes.md#comparing-runs).
- **Next:** [[giant-ticks]] (the main thread), [[drawing-thread]] (textures, the recorder), then the physics: the main thread waits some 1 ms for it, 30 times a second. The user: ".5mS is still worth it, especially if it's coming at an uneven pace".
- **Not decided:** the rest of the physics' queue natively. By the numbers not worth it (the lock is held for 0.07 ms a frame in all); the user has not been asked yet.
- **Not tried, by these notes:** the tank battle of the title with the versions since 2026-12-31, 20:00.

## Before (2027-01-01, evening): the bridge is the main thread, and part of it is waiting for command memory

The user: ".5mS is still worth it, especially if it's coming at an uneven pace, but we should look into those recordings and see what's the most costly, yes." So the rest of the physics' waiting stays on the list (half of 1 ms, 30 times a second), after what costs more.
At the bridge 6 refreshes are missed at 80 Hz and 213 at 90 (0.2.0): 11.1 ms is the edge. **The main thread does not fit** ([data](../docs/data/bridge-main-thread-2027-01-01.txt)): with the recorder on it needs 11 to 12 ms on average, over 11.1 in 41 and 55 % of the frames. Most is its own work (7.7 middle, 9.8 mean); 1.4 to 2.0 ms is waiting for a free block of command memory ([[early-block-labels]]), very unevenly; the physics 0.9. Without that wait 25 and 31 % of the frames would be over 11.1.
**[[early-block-labels]] one block behind is built and measured** (the user: "Yes you can build that change"): two pairs of runs, 85 and 180 missed refreshes to 38 and 39. On by default, and in the user's version on the Deck since 19:17.
**What is left there is the logic tick** (data, 5): 94 % of the frames over 20 ms have one in them, 7.3 ms long on the Deck (2.2 to 2.6 on the PC), beside 7 ms of ordinary work. [[giant-ticks]] has what is known about it. What the tick consists of: [[giant-ticks]].
**The Deck is at its limit of power there** (data, 9): 14.3 to 14.7 W in every run, the card 10.3 of 11.1 ms, the processor at 2.8 to 2.9 GHz. Runs of the same version miss 38 to 140 refreshes. [[sounds-in-turns]] takes 0.35 ms off the main thread, which cannot be seen in that. **Next (the user: "I think we should keep looking at the items on the CPU side, which will let the GPU clock higher"): all threads count, as they share the power with the card.** 48 ms of processor time a frame: SPU workers 19, our own drawing
threads 18, main 9 (data, 10). In this scene the drawing threads were 21.4 ms in 0.1.1. [[drawing-thread]] has what is next there.

## Before (2027-01-01, 00:50): the fight holds 90 Hz with the three rewrites

[Data](../docs/data/blood-meridian-2026-12-31.txt), 6: in the user's fight 2 and 2 refreshes missed, not 7 to 37, 1 % / 0.1 % low 80 / 60, not 47 to 73 / 28 to 49; all jobs 13.0 ms a frame, not 17. Most of it is the visibility ([[visibility-native]], the level's hiders), then [[particle-update]] and [[reverb-native]]. Branch setup/blood-2026-12-31.

**The physics** (the user: "start with making the heavy physics steps cheaper, I don't think we want to mess with when the game gets the physics results": so the results stay when they are). It is not heavy: a step is stalled when a worker loses its core while it holds the lock of Havok's queue (data, 7).
**Decided (the user, 2027-01-01): the queue and its lock natively** ("#2 is the "correct" fix in my opinion, so I'd go for that"). **The lock is done: [[physics-lock]]** (feature/physics-lock, on the fork since; on by default there; not in 0.2.0). With four busy programs beside the game the main thread's waits over 4 ms halve (429 and 477 to 211 and 236), the longest from 14 and 23 to 7 and 10 ms; the missed refreshes stay (some 700), because such a load takes the time from everything. Without load: no wait over 4 ms, 9 refreshes missed.
**The rest of the queue is not worth it by these numbers**: the lock is held for 0.07 ms a frame in all. The user has not been asked about that yet.
Not chosen: the game's threads before other programs on the Deck (rtkit, as [[less-spinning]] does for the pictures).
Open: most of the workers' waiting (30 % of their time in the physics) is for work that is not there yet, not for the lock.

## Before (2026-12-31, 23:35): Blood Meridian hands work back; three rewrites begun

The user after a long session on the Deck: "it can now hold 90 FPS with only the occasional dip in a heavy fight. The dips seem to be seeing heavy particle effects/shooting." [Data](../docs/data/blood-meridian-2026-12-31.txt): in that level particle updates with two special kinds, every visibility run and 4 in 10 reverb jobs go back to the
translated programs. Being made native with the user's go ("Yes, you can work on those three rewrites"), each by a helper on a branch of its own: feature/update-owners, feature/visible-hiders, feature/reverb-rest. The user recorded a fight there for the tests (route blood-fight).

## Before (2026-12-31, 21:55): all five candidates are built and measured on the Deck

The user: "The first two fixes make sense [...] I also think the native job manager and cheaper drawing are worth it." On the Deck ([data](../docs/data/cheaper-work-2026-12-31.txt), 4), test version setup/lean-2026-12-31:
- [[less-spinning]]: 0.9 ms of processor time a frame less, and the calls are more exact than ever: 1 of 6,000 late.
- [[ray-memory]] off: 1.1 ms a frame less in an explosion.
- [[draw-records]]: 0.3 ms less for the recorder.
- [[particle-update]]: nothing is given back any more (131,000 in two minutes before). With it all of the above on the way to the bridge (data, 5): jobs 25.0 to 22.6 ms a frame (two runs). No gain in the explosion. Whether more frames are ready in time cannot be told: 202, 850 and 981 of 6,000 were not in three runs of the same version.
- [[native-manager]] (setup/lean-manager, in the user's app on the Deck since 22:01): the managers 3.4 to 2.1 ms, all jobs 22.6 to 21.4. What is left (data, 7): 1.6 ms for visits with native jobs, 0.3 for visits that find nothing, some 0.6 for all jobs of the old way, nearly all of them the sound's. So a cheaper visit comes before the sound.

## Before (2026-12-31, 20:00): at 80 Hz the 15 watts are the limit, and the processor takes half of them

[Data](../docs/data/deck-cpu-2026-12-31.txt). On the way to the bridge the cores take 7 to 8 W, the graphics chip 3 to 4 at 1,050 of 1,600 MHz; a chip fixed at 1,400 takes 2 W from the cores and misses four times as many refreshes. 51 ms of processor time a frame: SPU workers
22, drawing 16, main thread 9. Candidates, by what they might bring (ms a frame, estimated) and risk: the presenting thread's spinning (1.5, low); the particle updates that are given back, five a frame in a fight (1, medium); a native job manager (1.5 to 2, high);
the ray memory off (nothing lost, simpler); cheaper draws (16 ms in all, [[drawing-thread]]). None is built.

## Before (2026-12-31, 16:00): a third less work for the SPU programs; the battle itself is still to be played

[[skin-card]], [[mix-native]], [[mp3-native]], [[decals-native]], [[lights-list-native]], [[schedule-native]], [[list-start]]: in the second level 23.6 to 15.3 ms a frame before the last two ([data](../docs/data/skin-card-2026-12-31.txt), 5). Next: the user plays the tank battle with it.
Left, and larger than any program: the time between the jobs (some 6 ms a frame, [[spu-work-on-the-gpu]]). **Built for that the same evening: [[particle-groups]]**, the particles' some 770 jobs of an update in some 40. On the PC jobs and job
managers together 5.1 to 3.6 ms a frame at 60; on the Deck 22.1 to 17.7 in the second level and 28.3 to 21.9 in an explosion. What was left between the jobs was 2.9 ms for some 200 runs, a third of it skinning's: [[skin-groups]] (on both since the evening: 0.5 ms a frame less). **The Deck holds 80 Hz in the second level and through an explosion**: 0 to 3 refreshes without a new picture in 15 to 37 s ([data](../docs/data/skin-groups-2026-12-31.txt)); the battle is not tried. Next: the user plays the battle with it (the players' version on the Deck has it). Known good saves and routes for such runs: [test-scenes](../docs/test-scenes.md).

## Before (2026-12-31)

**On the desktop the same place drops below 237 in one direction, and there the drawing thread is the limit** ([data](../docs/data/long-ticks-2026-12-31.txt), 6 to 8; first read wrongly as the logic tick). 3,300 to 3,900 draws and some 1,070 vertex uploads a frame at LEVEL OF DETAIL 300; the uploads are half of its time. The line of finished frames runs empty, so frames of 6.5 to 7 ms reach the screen. Next: F9 of the user in both directions, then what the uploads are ([[drawing-thread]]).

**Recorded by the user the same night, and there it was even: 99 % of the frames up to 18.5 to 19.6 ms** ([data](../docs/data/deck-battle-2026-12-31.txt)). The user: "it was more stable than expected. [...] I think that changing the various pacing setting in-game, or changing the decks menu cap can result in then getting stuck in a suboptimal state". The logs fit that (352 and 179 of 6,000 frames too late against 5), but the same changes by script did not bring it about, and it is not the build. Next: the user makes the changes through the menus, then plays the battle with the recording on (`captures/saves/deck-battle` is the save before it); compare the performance profiles of the two apps in Steam.
**The game crashed in the cut scene after it**: our fault, mended, [[particles-before]].
**What the processor does there:** skinning 5.2, particles 4.0, visibility 3.7, ray casts 3.5 of 31 ms of work a frame: all of these are native already. Only translated is 6.1 ms, and 3.9 of that is sound (mixing wws27, MP3 elf21 and elf22): the next to rewrite.

Before that: a recording by the user was needed, in the battle itself, with "K2XPC BTD test" (since that day the players' version plus the recording, nothing fixed: `tools/linux/deck/AppRun-test`; it keeps the last 900 MB of waits and jobs, some 3 to 4 minutes, and writes them when the game is left). Then `tools/k2xjobs.py`, `tools/linux/deck/read/longones.py` and `programs.py`.

The user, 2026-12-31: "The CPU is now the limit in areas where FPS actually drops; I saw it pulling up to 8.5W in the current area my deck save is in. There are dozens of enemies, a tank battle, rockets, explosions, etc. it's just about the worst case scenario."

## Known

- The user's session (491d8bc, the log alone, no clock in it; many caps and screen rates were tried in it, so only its last stretch counts: AUTO, screen at 60.003 Hz, about 4.5 minutes). Blocks of 300 frames average 59 to 61 a second all along; in the last 100 s, the battle, 99 % of the frames took up to 30 to 42 ms, the longest up to 53, and the chip 11.3 to 13.1 ms a frame.
- **The save does not show it**: standing at its checkpoint (db-1, 20 s still and 20 s firing, screen at 60.003 Hz) 60.0 a second, no picture off by more than 2 ms, the chip 8.8 to 9.1 ms a frame, 2.9 of 8 processor threads busy, the main thread 46 %. The battle comes later.
- The save is kept on this PC only (`captures/saves/deck-battle`).

## Timeline

- 2026-12-31, 17:00: the particles' jobs in groups; in the test version on the PC and in the Deck's version.
- 2026-12-31: opened; recorded; the crash after it found and mended; the bad state not reproduced.
- 2027-01-01 to 2027-01-02: the bridge at 90 Hz by threads and parts; block labels, the reader, particles in every frame, the soldiers later.
