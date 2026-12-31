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
docs:
  - data/deck-battle-2026-12-31.txt
  - data/long-ticks-2026-12-31.txt
  - data/particle-crash-2026-12-31.txt
---
## Now (2026-12-31)

**On the desktop the same place has spikes too, and there the cause is measured: the logic tick on the main thread** ([data](../docs/data/long-ticks-2026-12-31.txt)). It takes 2.3 to 2.8 ms there against 1.0 elsewhere, up to 5, and the main scene's draw list cannot start before it ends; each ms more of tick is about 1.5 ms more of the longest frame. Depends on where one looks (the user). Next: which functions, from a session of the user with `k2xplay.py --release --ticks`. Related: [[giant-ticks]].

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

- 2026-12-31: opened; recorded; the crash after it found and mended; the bad state not reproduced.
