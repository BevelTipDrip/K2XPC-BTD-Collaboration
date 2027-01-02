---
id: menu-cap
title: "KZ_MENU_FPS=60: menus, loading screens and films run at no more than 60 frames a second"
digest: "game_fps() is the one place that says a rate: menus by kbm_in_play(), after 0.5 s without play. A changed rate must reset `period` in jit_blank."
chapter: port
plain: "Menus and loading screens ran at up to 1,100 frames a second with nothing to show for it. They have a limit of 60 of their own now; in play the chosen frame rate is back at once."
gain: "menus: 1,100 → 60 frames a second; loading takes as long as before (5.8 s)"
area: runtime
status: active
default: on
origin: ours
upstream: candidate
files:
  - runtime/src/gcm.cpp
  - runtime/src/port_settings.h
  - runtime/src/defaults.cpp
  - tests/settings/test.cpp
symbols:
  - menu_fps
  - menu_rate
  - game_fps
  - jit_blank
settings:
  - KZ_MENU_FPS
tests:
  - tests/settings
docs:
  - data/menu-cap-2026-12-30.txt
issues:
  - "[[first-release]]"
depends_on: []
related:
  - "[[custom-cap]]"
  - "[[input-wait]]"
  - "[[steady-clock]]"
checked: 2026-12-30
---
## What it does

The user, 2026-12-30: "Make sure you put an Upper limit on the menu/loading screen FPS caps, because it can end up running at hundreds of frame per second doing absolutely nothing. Really, we should keep menu/loading capped at 60 via a seperate cap."

- While no mission is played (main menu, pause menu, loading, films) and has not been for half a second, FRAME RATE is at most 60. Not a row of the menu: a switch, `KZ_MENU_FPS` (0: no limit), 60 in `defaults.cpp`.
- A lower rate stays: 30, 45, a CUSTOM below 61, AUTO on a screen of up to 61 Hz, HALF MONITOR up to that.
- Play is what `kbm_in_play()` says: the engine's own test whether the game or a menu is on top of its list of modes, asked with each tick of the controller.
- Real-time cut scenes are play; their own 30 comes first.

## Invariants

- Everything that asks for the rate goes through `game_fps()` (gcm.cpp). The rows of the menu show the player's choice, and FRAMES AHEAD and FRAME RESERVE at AUTO go by that too: in a menu it does not matter.
- Half a second: a single long frame in play must not count as a menu (`kbm_in_play` gives up after 150 ms).
- A changed rate starts the measurement of the time between blanks afresh (`jit_blank`): its running mean let the input wait aim at blanks that had gone by, for some 30 frames.

## Interactions

- Measuring in menus (start times, menus at 1,000 a second): `KZ_MENU_FPS=0`.
- [[steady-clock]] uses the same signal for the Deck's graphics clock.

## Evidence

- `tests/settings`: 77 checks, 21 of them of this rule, 0 wrong.
- PC, [data](../../docs/data/menu-cap-2026-12-30.txt): 59.9 to 60.1 a second in the pause menu at VRR and at 120; the level loads in 5.8 s with the limit and 6.0 without; after a pause one frame of up to 22.6 ms, then the chosen rate.
- Steam Deck, uncapped: 60.0 a second in the menus, 87 to 89 in play. On in the versions the user has played since 2026-12-31; not looked at by itself.

## History and pitfalls

- 2026-12-30: asked for and built the same evening, in `release/btd-0.1` as f5d2dff (this PC only), after release 0.1.0.
- The worry that loading does its work a piece a frame, and so takes longer at 60, was measured and is not so in the second level.
