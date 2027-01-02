---
id: even-pace
kind: issue
title: "Even frames on the screen: when each is shown, what the driver does with it, and the game's own steps of time"
state: done
priority: high
opened: 2026-12-24
updated: 2027-01-02
cards:
  - "[[queue-stages]]"
  - "[[frames-ahead]]"
  - "[[post-at-once]]"
  - "[[present-thread]]"
issues:
  - "[[drawing-thread]]"
  - "[[upstream-contributions]]"
docs:
  - data/even-pace-2026-12-24.txt
  - data/cap-2026-12-27.txt
  - data/cap-fight-2026-12-27.txt
  - data/present-thread-2026-12-28.txt
  - study-medievil-performance.md
---
## Now (2027-01-02): done

Verified by the user on 2026-12-28 (below): [[post-at-once]] and [[present-thread]], on by themselves in our releases. On this PC 0.2.0 holds the cap in all six test scenes ([release 0.2.0](../docs/data/release-0.2.0-2027-01-01.txt), part 2).
What follows it: the delay that it costs in [[input-latency]], the Steam Deck in [[deck-pacing]], the presenting thread after a hitch in [[presenter-holds-back]]. Not tried: cards of AMD and Intel on Windows.

## Before (2026-12-28): verified by the user, in `work` and in what we play

**The user, 2026-12-28, after playing the build with all of it:** "nothing stood out to me, and the performance was phenomenal. The game stayed nearly locked at the cap in the .1% and 1% lows my entire session." The session's own log (02:07, 3.3 minutes, the present calls): after the loading 1 % / 0.1 % low 236/214, 236/235 and 237/236 fps, minute by minute; no frame of play over 5.5 ms in the last two.


[[post-at-once]] and [[present-thread]], in `work` since 73e396b. [Data](../docs/data/present-thread-2026-12-28.txt). At RTSS's 237, 8 cores: present calls 212 to 218 / 195 to 214 fps, now 236 to 237 / 236 in every view
(RTSS's own overlay: 190.9/182.2 to 234.4/224.1); frames whose movement is off by more than 0.25 ms on the screen 3, 39 and 27 %, now 0.3 to 0.7. Six cores: the same, but standing in the heaviest view it was so in one of two runs.

- **The price: 19.4 ms from the game's step to the refresh, not 13.9** (corrected 2026-12-29: 15.2 and 9.7 were 4.2 ms too short). Without a frame in reserve (`KZ_PRESENT_RESERVE=0`) 15.6 ms, off in 0.2 to 4 %. One frame ahead instead of two: uneven again (7 to 14 %).
- **To win it back later:** hold the game's frame start until there is just enough in hand (what Reflex is made for), and use the tick's known times.
- Without a limit not measured yet (RTSS runs on this PC); the recorder's own pace is then the card's, and the thread should cost nothing.

## Before that (2026-12-28): a wait for the card at the end of every frame

The user took a WPR and PresentMon capture of a fight and one "where a persistent jitter is visible while just looking at a wall (very very low load)"; "I think we more than enough headroom, especially with any type of buffering, to present evenly."
[Data](../docs/data/cap-fight-2026-12-27.txt).

- **The monitor is as uneven as RTSS's graph** (218/206 fps at the wall): RTSS hands the frame over and sleeps after that. Below, "behind it 237" is the return of our call and says nothing about the picture.
- **Every frame ends with a round trip to the card:** the user interrupt waits until the card is done with what was drawn; its handler starts the post effects, which the card itself does now, and opens the gate that the flip waits behind. On the
  console the SPUs needed the picture. With the thread that sends asleep in the limiter, the card begins only when it wakes: so the frame's length is the card's time, which falls on one of two batches, 0.4 ms apart. That is the jitter at the wall.
- **To do, in this order:** (1) `KZ_SIGNAL_NOW=1`, upstream's own test switch: hand it over at once; safe only while the card does the post effects (not in frames left to the SPUs: `sub_0054CE18` decides after the interrupt, so it has to wait there then);
  (2) a presenting thread of its own. (3) Three threads poll, about two and a half cores of waiting: for six-core processors.

## Before that (2026-12-27, night): why the lows fall at the cap

**The user:** "the 1% and .1 lows going down because of the cap strikes me as odd. A proper cap should help frametime stability if anything, but we dealt with a similar issue in MediEvil. [...] one thing that helped a lot was "present on vblank
thread" and another thing that might help would be trying to sync present to acomodate the events that are known long frames (15hz tick)." And: "it's worth using an external CPU and/or GPU profiler to look at the entire stack".

- **Measured** in three sessions of the user at 237 (`k2xcap.py`, [data](../docs/data/cap-2026-12-27.txt)): in front of the limiter 1 % / 0.1 % low 195/142, 218/194, 217/160 fps; behind it 237/187, 237/235, 237/199. The thread that records and
  submits our draws ("gpu recorder") also makes the present call and sleeps in it, 2.3 of 4.2 ms, inside RTSS's hook. So each frame's work begins only when the one before has been let go: a longer one comes later by just what it is longer, and
  more than 2.3 ms too much misses its slot. RTSS's graph shows the times in front.
- **MediEvil:** the vblank thread presents and sleeps (inline-present, "the user's two essential settings" with the precise tick), apart from the threads that draw; frames queued 2 since 2026-12-16 ("at 1 the pacing jitters at the cap").
- **Model** (comes to the measured numbers with nothing in reserve): a presenting thread of its own with one finished frame in reserve: 237/237 in all three, frames over 5.5 ms 17, 0, 7 to 2, 0, 1. A finished frame then waits 6.6 ms, not 2.3.
  The first session was one frame ahead: so perhaps instead of [[frames-ahead]], for the same delay as today. Not built, not measured.
- `KZ_EVEN_PACE` has such a thread, but with a pace of its own beside it, never to be used at another limiter's rate. Wanted: only the thread, the limiter sleeps there.
- **The tick (15 Hz):** its usual 2 to 6 ms more would go into the reserve. Building the reserve up only before a tick could win back some of the delay later; a delay that changes makes motion uneven, so not first.
- **To check then:** frame starts and the game's clock (sub_0066D468) as well as the present calls: frames that start in bursts and are shown evenly move unevenly.
- **Next to it, a trace from outside** (WPR and PresentMon, `capture-session.ps1 -Gpu -WprKey F10`): the driver, RTSS's hook, Windows, other programs. MediEvil: MSI Afterburner's polling held its drawing thread for up to 33 ms. Not run on
  K2XPC yet. Running on this PC besides RTSS: NVIDIA's overlay (five processes); no Afterburner.

## Before that (2026-12-24, night)

**The user, 2026-12-24:** "We'll see how well the even pacing works, it's worth trying. Though even pacing even the camera is in motion is probably the most critical. It's worth looking at MediEvil's frame pacing work too [...] after all the work of the
frame is done and it's ready to display, how even is the time bet that and the frame actually being presented? Also, right now I believe we are showing the game through the desktop window manager, it might be worth checking pacing in full screen."
And: "We can also implement reflex instead of using RTSS, which should be done anyway."

**Everything before this day was measured on the queue thread, at the flip.** After it come the recorder, the card, the driver's copy and the monitor. `KZ_PACE_LOG` now notes them all, with the monitor's refreshes (with G-Sync one comes
with each frame), and `tools/k2xscreen.py` reads it.

**Built, off unless `KZ_EVEN_PACE=1`** (branch `v110/16-even-pace` in `K2XPC-upstream`, `KZ_PACE_LOG` on `v110/17-pace-log`; not in `work`, not pushed). Four things, each needed:

1. **A thread of its own hands the frames over**, each as long after the one before as the last ten took to make. That time changes by 0.1 ms a frame at most (0.2 upwards), so a view that gets heavier is followed without a jump. 3 ms in hand.
2. **Our work on the card at low priority** (NVIDIA; MediEvil's queue-priority): the driver shows a Vulkan picture through a copy of its own, which otherwise waits for the next frame's draws.
3. **The driver's own threads raised.** `vkQueuePresentKHR` returns after 0.13 ms, and threads of nvoglv64.dll and nvwgf2umx.dll do the rest, at the usual priority, behind the game's workers. Found by elimination, MediEvil does not have it.
4. **The game's clocks go by the pace** (sub_0066D468). They took the bare time since the last frame, so on even pictures things still moved unevenly.

At the monitor, two runs each unless said ([data](../docs/data/even-pace-2026-12-24.txt)); "without" is the series of twelve, "with" also has the two queue threads ([[queue-stages]]), which pay now:

| | without | with |
|---|---|---|
| second level, swinging: 1 % / 0.1 % low | 121 / 111 fps | **136 / 129** |
| change from frame to frame, 99 % | 2.21 ms | **0.71** |
| frames that differ from the one before by over 1 ms | 9.4 % | **0.2 %** |
| what moves is shown wrong by (sd) | 0.44 ms | **0.08** |
| Corinth Sands, swinging: 1 % / 0.1 % low; over 1 ms | 139 / 125; 13 % | **189 / 177; 0.1 %** |
| Corinth Sands, the way round, at the cap: 0.1 % low; over 1 ms | 165; 1.5 % | **211; 0 %** |
| six cores, second level, still (one run): 1 % low; over 1 ms | 100; 47 % | **125; 1.1 %** |

- **The price is time:** from the flip to the hand-over 3.8 ms, at the cap 6, where it was 0.1. The user, 2026-12-24 (of frames ahead): "+4ms of latency is more than worth the trade off".
- **The desktop window manager is not in the way:** in borderless the refresh follows the frames (G-Sync works). Fullscreen (exclusive allowed) was the same in the bare test.
- **From done to the screen, by itself** (a test program, frames handed over exactly every 6 ms): refreshes uneven by 0.04 ms (sd) with an idle card, 0.15 with the next frame's work beside it, 0.03 to 0.05 with that at low priority.
- **Reflex** (VK_NV_low_latency2) as the cap: alone as good as our own (0.3 % of the refreshes over 0.5 ms at 210 fps), together with the even pace worse in every form tried (216 fps when asked for 225, 24 % over 0.5 ms). Kept on `keep/pace-experiments`. What it is
  made for, starting a frame as late as possible, is not tried: the way to win back the time above.
- **Tried and dropped:** presenting through a queue of the compute family (the device is lost), without a semaphore (no difference), keeping the card quiet around the hand-over (no difference), Vulkan's "first pixel out" times (they stop in borderless).
- `KZ_CAP=fps` caps. Never at the rate of another limiter (RTSS has 237 here).

**To play it:** `py -3.14 kb/tools/k2xplay.py` (with the two queue threads, at most 230 frames a second); `--no-pace` the series without. It ends with the lows at the monitor.

**Next:** the user plays it; a setting for it and for the cap in PC SETTINGS; the start of the game's frame held back at the cap, by Reflex or by ourselves; AMD and Intel (the priority and the threads are only tried on NVIDIA); MediEvil may
gain from the driver's threads too.

## Evidence

[Data](../docs/data/even-pace-2026-12-24.txt). Vulkan's checker (KZ_VALIDATE=1, with the window changed and minimised): nothing that plain 1.1.0 does not report too. Suites: 0 failed.

## Timeline

- 2026-12-24: proposed after [[queue-stages]] made more frames but less even ones; simulated, built, measured.
- 2027-01-02: closed, in a review of all notes.
