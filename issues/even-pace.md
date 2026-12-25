---
id: even-pace
kind: issue
title: "Even frames on the screen: when each is shown, what the driver does with it, and the game's own steps of time"
state: open
priority: high
opened: 2026-12-24
updated: 2026-12-24
cards:
  - "[[queue-stages]]"
  - "[[frames-ahead]]"
issues:
  - "[[drawing-thread]]"
  - "[[upstream-contributions]]"
docs:
  - data/even-pace-2026-12-24.txt
  - study-medievil-performance.md
---
## Now (2026-12-24, night)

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
