---
id: drop-in-long-play
kind: issue
title: "After ten minutes and more of play the frame rate drops, and stays down even with nothing going on"
state: open
priority: high
opened: 2026-12-26
updated: 2026-12-26
cards:
  - "[[particles-half]]"
  - "[[wait-audit]]"
  - "[[particle-feeders]]"
issues:
  - "[[main-thread-waits]]"
docs: []
---
## Now (2026-12-26): cause not known, the next session records it

**The user, 2026-12-26:** "I played for a long time, the game ran fairly well outside of one or two instances where the FPS just completely tanked. It was happeneing when I quit the game, not entirely sure why."

**What the session shows** (work-20261226-105322, 14.7 minutes, work 884b3d5; frames as the game makes them, limiter at 237):

| Stretch | Average | 1 % low | Frames over 6 ms a second |
|---|---|---|---|
| 6:20 to 13:00 | 237 | 208 to 225 | 0 |
| 13:20 to 14:00 | 230 to 233 | 129 to 135 | 4 to 16 |
| 14:20 to the end | 196 to 212 | 109 to 112 | 24 to 48 |

- **Not the card:** 2.1 to 2.3 ms a frame all through, 1,240 draws at the end, fewer than before.
- In the last 15 s no texture was loaded at all, as when the game is paused, and it was slowest then. So it is not the work of the fight [inferred].
- The drawing thread needs about a fifth more for each draw from 14:16 on: as if cores were shared or slower [inferred].
- Windows' log: NVIDIA's performance monitor (service FvKMDSvc) was started at 11:02:42, 11:03:46 and 11:07:51. The last is when the middle frame goes from 4.2 to 4.9 ms; the drop had begun a good minute before. The first two did nothing.
- Below 200 fps on average it never went in this count. What the user saw is not known yet: if it was much less, the fault lies between the game and the screen.

**Ruled out: updates of the particles that end early** ([[particles-half]]). They go together with the bad stretches (correlation -0.62; 29 to 41 % of the updates in the last one). But with effects taken out and put in all the time, some 60 a second, the same view gives 1 % / 0.1 % low 222 / 197 fps with the way it is now, 223 / 202 with the engine's own list, 221 / 186 without any.

**What records now:** `k2xplay.py` keeps the last four to five minutes of all waits (`KZ_WAITS_LAST=900`, [[wait-audit]]), the log has the number of particle systems and what their blocks take, and `k2xcpu.py` watches what other programs take of the processor. So: quit while it is slow, or soon after.

## To look at when it comes back

1. Number of particle systems (350 to 365 at the start of the second level): does it grow?
2. Other programs' share of the processor (`captures\frames\*.cpu.csv`).
3. What the main thread waits for in the slow frames against the ones before (`k2xwaits.py`).
4. Presents against flips: does the screen get what the game makes?
