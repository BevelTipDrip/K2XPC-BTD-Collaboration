---
id: drop-in-long-play
kind: issue
title: "After ten minutes and more of play the frame rate drops, and stays down even with nothing going on"
state: done
priority: high
opened: 2026-12-26
updated: 2027-01-02
cards:
  - "[[particles-half]]"
  - "[[wait-audit]]"
  - "[[particle-feeders]]"
  - "[[sound-rays]]"
issues:
  - "[[main-thread-waits]]"
docs:
  - data/pile-of-effects-2026-12-26.txt
---
## Now (2027-01-02): done

The cause was [[sound-rays]]: effects piled up. Mended in b9a06c1, and the user played 12 minutes without a pile (2026-12-26, below). No later session in these notes has it again.
What was left of it, the explosions themselves: [[explosion-rays]].

## Before (2026-12-26, evening): the cause is [[sound-rays]]

[Data](../docs/data/pile-of-effects-2026-12-26.txt). Found with a route the user played, played again by the script with one switch changed at a time.

- **`KZ_SOUND_RAYS=33` makes the game start one bundle of effects over and over**, some 25 times a second at each of four places near the user's checkpoint. Neither the canisters nor the shots matter: it begins on the way there.
- **The engine never ends an effect that is near but out of sight** (rule of wws03, 04EA0). So each of them stays, with its particle blocks, and every update carries all of them along. That alone is the engine's own and harmless.
- **Without the switch, all else on: 8 instead of 825, and no spike.** Last 40 s of the route: 1 % / 0.1 % low 221 / 219 fps instead of 134 / 111, longest frame 4.8 instead of 10.6 ms. One run each; the counter-test (the switch added to a clean set) agrees.
- Not the cause: [[hzb]], [[tick-spread]], [[particle-feeders]] and the other particle changes (without them the pile is less than half as big, but there).
- Off in the play command and in the published list since then (the user: "Yes").
- **Why, and closed on its branch** (`feature/sound-rays-together`, e53efd2): all rays share one queue, the sounds serve it in every frame, and in the frames left out nobody did. Something that asks for the ground below then had no answer, stopped its effect and began anew.
  With the queue served in every frame: fewer than 8 stuck effects at any time on the user's route, 2 of 28,914 frames over 7 ms (215 before). In `work` as b9a06c1, in the play build and on again since the evening (the user: "Yes"); all four suites pass.
- **Played by the user, 12 minutes, 2026-12-26, 16:59: at most 413 systems, no pile.** "The tanks section was fairly clean". What is left are the explosions themselves: [[explosion-rays]].
- `feature/particle-put-off`: not needed for this.

## Before (2026-12-26, afternoon): particle systems pile up

**The next session caught it** (work-20261226-131823, 2.3 minutes from the last checkpoint). The log counts the particle systems: 543 after 57 s, 530, 769, 884, 1,097, **1,148** at 131 s. At the start of the second level there are 350, for twelve minutes. Every update goes through all of them, seen or not.

- **The user:** "After 10-15 minutes of play, I blew up some explosive cannisters in a guard tower, then a large amount of high amplitute spikes populated the frametime graph, and they persisted." and, of this session: "blew up the cannsisters and the spikes showed up. This time, they went away after a few seconds [..] I looked to my right towards a small gun-rack, and a persistent wave of
  spikes showed up. Oddly, the second set of spikes is in an area without.. really much of anything happening." "The correlation between the heavy particle effects and the waves showing up makes me thing that system os going out of whack in a way we aren't currently measuring".
- In the spikes the main thread waits 2.5 to 2.8 ms a frame for job lists to empty (622C0, 627CC), 0.1 when it is good; SPU work 15 ms a frame, not 10; the card 2.1 to 2.3 as ever.
- At the canisters (57 to 71 s) the area of the last particle program was full: 2,047 of 2,048 KB.
- **Standing at the checkpoint nothing grows** (sk-all, sk-half, sk-none, two minutes each, shooting too): 331 to 348 systems, as played, without half rate, and without any of our particle changes. So it needs the way on or the explosions.
- **It is one kind of effect, at four places round the canisters** (stock-20261226-135107, played by the user): 30BBA270 at 65.67 102.89, 72.36 89.23, 68.07 104.26 and 74.56 90.90. 134 of them four seconds after the first, 736 after 35 s, 640 to 775 from then on, 700 of about 1,000
  systems. Nearly all are ended (+289), one reference left, and **all still hold particle blocks**: the engine takes a system out when its blocks are empty, and these never are. At one place no new one came after 160 s and the 116 there stayed to the end, 30,000 updates old.
- **Why it comes and goes, the picture being the same**: the jobs of the update just fit into 4.2 ms, or just not. Flat (214 to 228 s) against spikes (138 to 146 s): the main thread waits 0.7 against 2.8 ms a frame in 622C0 and 627CC, 4,474 against 6,418 particle blocks a frame; the pile is about the same.
  What makes the blocks go up and down is not known.
- **Open: who keeps the particles alive, the game or one of our changes.** The canisters cannot be seen from the checkpoint, so the test script plays a route that the user has played (`tools/k2xroute.py`; test version `feature/particle-stock`), with and without our particle changes.
  That version also writes stuck systems byte by byte (`KZ_TEST_STOCK_DUMP`) and who made them.

## Before (2026-12-26, noon): cause not known, the next session records it

**The user, 2026-12-26:** "I played for a long time, the game ran fairly well outside of one or two instances where the FPS just completely tanked. It was happeneing when I quit the game, not entirely sure why."

**What the session shows** (work-20261226-105322, 14.7 minutes, work 884b3d5; frames as the game makes them, limiter at 237):

| Stretch | Average | 1 % low | Frames over 6 ms a second |
|---|---|---|---|
| 6:20 to 13:00 | 237 | 208 to 225 | 0 |
| 13:20 to 14:00 | 230 to 233 | 129 to 135 | 4 to 16 |
| 14:20 to the end | 196 to 212 | 109 to 112 | 24 to 48 |

- **Not the card:** 2.1 to 2.3 ms a frame all through, 1,240 draws at the end, fewer than before.
- **The user, asked:** "The average was high, but the .1% lows went from tracking the average within a few percent, to 100FPS, possible worse. The worst Instance of it I was was in the last 30-45 a seconds of play (the game wasn't paused by the way, my camera was just static)". So it is in the game itself, not between it and the
  screen, and it is no pause.
- The drawing thread needs about a fifth more for each draw from 14:16 on: as if cores were shared or slower [inferred].
- Windows' log: NVIDIA's performance monitor (service FvKMDSvc) was started at 11:02:42, 11:03:46 and 11:07:51. The last is when the middle frame goes from 4.2 to 4.9 ms; the drop had begun a good minute before. The first two did nothing.
- **More work than fits, not a rhythm:** with the camera still (862 to 880 s) frames of 2.4 to 8 ms alternate without order, 4.9 ms on average; nothing at the 15 ticks a second. And with 1,240 draws, half of those at the start of the second level, which holds 237 fps. So the load is something that is not on the screen [inferred].
- The user opens NVIDIA's overlay when something is wrong, and knows that it disturbs the frame times itself.

**Ruled out: updates of the particles that end early** ([[particles-half]]). They go together with the bad stretches (correlation -0.62; 29 to 41 % of the updates in the last one). But with effects taken out and put in all the time, some 60 a second, the same view gives 1 % / 0.1 % low 222 / 197 fps with the way it is now, 223 / 202 with the engine's own list, 221 / 186 without any.

**Ruled out: time alone.** One run of 12.5 minutes at the start of the second level (soak-1, four minutes each shooting, swinging, standing): no half minute worse than the first. Standing at the end 1 % / 0.1 % low 223 / 221 to 222 fps for four minutes. Particle systems 346 to 356 all through, at most 368. Other programs 0.42 threads on average; Windows Defender
(MsMpEng) took 0.7 to 0.8 for some seconds in the first minute, without a trace in the frames. So it needs a place or an event of the game.

**What records now:** `k2xplay.py` keeps the last four to five minutes of all waits (`KZ_WAITS_LAST=900`, [[wait-audit]]), the log has the number of particle systems and what their blocks take, and `k2xcpu.py` watches what other programs take of the processor. **F8 in the game saves the last minute at once** (the user's idea), so there is no need to quit. The user, 2026-12-26: "Let's test with the recording before we make changes to either side."

**Switches of the session that had it:** all as played, among them [[queue-stages]], [[tick-spread]], [[particles-half]] with what belongs to it, [[vertex-vram]]. The ten minutes of the night before had no such drop, at another place, and differed in four things: vertex-vram off, [[physics-first]] on, the shared area of [[particle-feeders]], four places in [[program-table]].
During the drop the renderer waited 0 times for the card, made 0 pipelines, had 149 write faults in 90 s, and dropped no texture. The user's guess: "something running out of memory/overflowing, a fault of some kind stalling the render pipeline, or a system we haven't tuned".

## To look at when it comes back

1. Number of particle systems (350 to 365 at the start of the second level): does it grow?
2. Other programs' share of the processor (`captures\frames\*.cpu.csv`).
3. What the main thread waits for in the slow frames against the ones before (`k2xwaits.py`).
4. Presents against flips: does the screen get what the game makes?

## Timeline

- 2027-01-02: closed, in a review of all notes.
