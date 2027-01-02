---
id: frames-ahead
title: "KZ_FRAMES_AHEAD=2: the game works two frames ahead of the card, and hides its 15 Hz tick"
digest: "The wait at 53F334 only throttles; the engine's wait for the last flip (47A68) still bounds it. frames_ahead() is in gcm.h: renderer tests link without gcm.cpp."
chapter: ahead
plain: "The game waited until the graphics side had finished the frame before. With one frame more between them, a slow frame on one side no longer stops the other. Costs up to one frame of delay."
gain: "1 % low 187 → 213 fps in a light view, 143 → 151 in a heavy one"
area: renderer
status: active
default: mixed
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/gcm.cpp
  - runtime/src/gcm.h
  - runtime/src/gpu/state.cpp
symbols:
  - sub_00048AE8
  - frames_ahead
  - early_label
settings:
  - KZ_FRAMES_AHEAD
tests:
  - tests/rsx
docs: []
issues:
  - "[[cpu-one-frame-ahead]]"
  - "[[main-thread-waits]]"
depends_on: []
related:
  - "[[particle-feeders]]"
  - "[[frame-ahead]]"
  - "[[early-block-labels]]"
  - "[[occlusion-old-counts]]"
checked: 2027-01-02
---
## What it does

The user's aim, from MediEvil: "things are set up to let the CPU run ahead, to the GPU is always one frame behind". Two things kept the game at the card's heels:
1. **The engine:** when the main thread has started a frame's draw lists (end of sub_53DBB8), it waits at 53F334 (sub_48AE8, stands at 48B18) until the label E00104B0 has the number of the frame before, which the queue
   stores when it has gone through that frame's commands: about 4.3 ms of work on one thread in a heavy view. With `KZ_FRAMES_AHEAD=2` it waits for one number less.
2. **The runtime:** `early_label` gives that label before the card has finished, but only if the card is done with the frame before. With 2: while fewer than two are not done.

## Invariants

- After the wait at 53F334 the engine only counts the frame up (+376 of the scene) and writes the next label: nothing that needs the old commands gone. The 256 KB blocks of frame memory come back by labels of their own
  (E0010480).
- Bounded still: with a limiter the main thread now stands at 47A68, the engine's wait for the flip of the frame before.
- 0: `early_label` never gives the label early: as before upstream had it. The engine itself still starts a frame while the card works on the one before; waiting for its own frame it does not do.
- 3 and 4 lower only the runtime's condition further; the engine's wait goes one back, not more. Not tried.

## Interactions

- On by itself on Windows only (`auto`: 2 at UNCAPPED and VRR, 1 at a rate of the game's own). On Linux AUTO is 1, and 2 while the card is nearly full ([[ahead-auto]]).
- **Delay:** where the card or RTSS sets the pace, a picture is a frame older (4.2 ms at 237 fps). The user: "+4ms of latency is more than worth the trade off."
- **Pixel counts:** the engine has a place for even and one for odd frames. `report_wait` waits only for a count the queue has come to; further ahead the main thread can read the older one (as with `KZ_OCCLUSION=2`) [read in
  the code, not measured]. To look for: lights and glows that come or go a frame late.
- K2XPC's own limiter (`input_soon`) holds the main thread back to read input late: against this one. Not tried together.
- Hooks sub_48AE8: the game code is built anew.

## Evidence

- **0, 1 and 2 side by side (2026-12-29, [data](../../docs/data/frames-ahead-0-1-2-2026-12-29.txt)).** Behind RTSS at 237, from the input to the screen 13.1, 14.6 to 15.0 and 17.3 ms; what moves by the game's clock off by over 0.25 ms in 0.1 to 0.5, 9 to 16 and 0.1 to 0.3 % of the frames (what the mouse turns off by over 1 ms: 22, 90 to 99, 23 %: k2xlatency.py's "seen wrong" is that). 0 costs no frame rate, not even with a full card. Through an explosion it has nothing in hand: 0.1 % low on the
  screen 201 against 217, on six cores 159 against 184. At 120: 18.6, 18.8, 26.7 ms.
- **In the menu since then** (FRAMES AHEAD: AUTO, 0, 1, 2; release/btd-0.1), at once and without a new start. The user: "We should probably makes this user selectable as 1, or 2 frames. Does 0 frames technically work? What's the penalty?"

- **`auto` (db5b7cb, 2026-12-29; in releases for Windows): 2 at UNCAPPED, 1 at a rate of the game's own.** Behind RTSS at 237, 1 % / 0.1 % low of the game's own frames in three views: one ahead 107 to 114 / 101 to 103, two ahead 185 to 207 / 173 to 192
  (`KZ_PRESENT_RESERVE` 0 or 1 makes no difference). The monitor's refreshes were even in both (222 to 230). So frame times taken in the game and on the screen can tell different stories: with one ahead the screen is even and what is on it moves unevenly.

- **Why** ([data](../../docs/data/frames-ahead-2026-12-23.txt)): in the heavy part of the user's own play (run feeders, 40 to 80 s) the main thread waited 2.27 of 5.51 ms for the card's side in ordinary frames, while the first frame of a tick had 2.0 ms
  more work and 0.6 ms of Havok: 6.72 ms. 69 to 92 % of the longest 1 % of frames lay at a tick.
- With only the runtime's condition changed (runs fa): labels had come early in every frame before too, no clear difference.
- **Both, two pairs of 35 s a view**, the second in the other order, before the limiter: light view 1 % / 0.1 % low 185 / 161 and 188 / 155 to **212 / 192 and 213 / 206 fps**, frame to frame p99 1.92 and 1.74 to **0.88 and 0.71 ms**;
  smoky view 141 / 127 and 144 / 127 to **149 / 139 and 153 / 139 fps**, 2.60 and 2.57 to 2.23 and 2.20 ms. A third run (8 s) the same.
- No flashing (`tools/k2xflash.py`), pictures as they should be. Renderer suite 577 checks in six variants, with 2 as well: 0 failures; SPURS suite 0 failed.
- **Played by the user** (run ahead2, 2026-12-23 23:42, KZ_FRAMES_AHEAD=2 with the switches of that evening): no crash, ended normally; 1 % lows by 12 s 134 to 149 fps in the busy parts. The user has not said how it looked or felt.

## History and pitfalls

- 2026-12-23: found when the user's play showed the main thread waiting for the card in ordinary frames and too late in ticks. Built, run, merged into `work`.
- Test programs that do not link leave the old exe behind: look at its time before believing the suite (twice that day).
- **2026-12-24, by itself on plain 1.0.9: no gain** (smoky 1 % low 88 and 114 fps without, 101 and 111 with; light none; [data](../../docs/data/upstream-first-2026-12-24.txt)). It needs the main thread to wait less for jobs first.
