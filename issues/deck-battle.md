---
id: deck-battle
kind: issue
title: "Steam Deck: in the tank battle single frames take 30 to 42 ms, and the processor is the limit"
state: in progress
priority: high
opened: 2026-12-31
updated: 2026-12-31
cards: []
issues:
  - "[[deck-pacing]]"
  - "[[first-release]]"
docs: []
---
## Now (2026-12-31)

**Waiting for a recording by the user**, in the battle itself, with "K2XPC BTD test" (since that day the players' version plus the recording, nothing fixed: `tools/linux/deck/AppRun-test`; it keeps the last 900 MB of waits and jobs, some 3 to 4 minutes, and writes them when the game is left). Then `tools/k2xjobs.py`, `tools/linux/deck/read/longones.py` and `programs.py`.

The user, 2026-12-31: "The CPU is now the limit in areas where FPS actually drops; I saw it pulling up to 8.5W in the current area my deck save is in. There are dozens of enemies, a tank battle, rockets, explosions, etc. it's just about the worst case scenario."

## Known

- The user's session (491d8bc, the log alone, no clock in it; many caps and screen rates were tried in it, so only its last stretch counts: AUTO, screen at 60.003 Hz, about 4.5 minutes). Blocks of 300 frames average 59 to 61 a second all along; in the last 100 s, the battle, 99 % of the frames took up to 30 to 42 ms, the longest up to 53, and the chip 11.3 to 13.1 ms a frame.
- **The save does not show it**: standing at its checkpoint (db-1, 20 s still and 20 s firing, screen at 60.003 Hz) 60.0 a second, no picture off by more than 2 ms, the chip 8.8 to 9.1 ms a frame, 2.9 of 8 processor threads busy, the main thread 46 %. The battle comes later.
- The save is kept on this PC only (`captures/saves/deck-battle`).

## Timeline

- 2026-12-31: opened.
