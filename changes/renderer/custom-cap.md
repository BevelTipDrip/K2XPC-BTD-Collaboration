---
id: custom-cap
title: "FRAME RATE: CUSTOM: any cap to a thousandth, on a beat that gives way to a late frame"
digest: "A late frame may shift the beat only until it is caught up with (0.99 of a step): moved for good, 60 became 58.8. Same on every system: never follow the screen."
chapter: ahead
plain: "Players can type their own frame rate cap in the launcher, such as 59.997. A picture that comes late is shown at once, and the beat catches up in small steps, so it suits screens with and without a variable refresh."
gain: "in a model only: 1 % low at a cap that is a little too heavy 154 → 188, much too heavy 97 → 144; the same where the cap is held"
area: renderer
status: active
default: on
origin: ours
upstream: candidate
files:
  - runtime/src/gcm.cpp
  - runtime/src/gpu/vk.cpp
  - runtime/src/port_settings.cpp
  - runtime/src/port_settings.h
  - runtime/src/launcher.cpp
  - runtime/src/launcher_data.inc
  - linux/src/launcher.cpp
  - tests/settings/test.cpp
symbols:
  - vblank_main
  - beat_for
  - fps_order
  - cap_parse
  - type_cap
  - ask_cap
settings: []
tests:
  - tests/settings
docs:
  - data/custom-cap-2026-12-30.txt
issues:
  - "[[first-release]]"
depends_on:
  - "[[present-thread]]"
related:
  - "[[screen-rate]]"
  - "[[frames-ahead]]"
  - "[[mouse-cut]]"
checked: 2026-12-30
---
## What it does

The user, 2026-12-30: "It might be wise to let players set arbitrary FPS caps, ideally with a lot of granularity (like 59.997hz)", "we should also make sure we order them from smallest to largest", "Let's do it in the launcher, and we'll come back around to the in-game menu."

- **The number**: CUSTOM CAP in the launcher (Windows: the text field the game's own text entry already has; Linux: a page of its own, typed or with the arrows), 30 to 1000, kept as `custom_fps` in thousandths in port_settings.txt. FRAME RATE: CUSTOM (`fps -4`) uses it. `KZ_FPS=59.997`, with a point, for a run.
- **The beat** (`kz_beat_moves`): the queue thread takes the engine's leave (one label, ED18D0). Where it took it more than 0.3 ms late, the vertical blank thread gives the next one 0.99 of a step after that, and so on until the grid is caught up with (more than a step behind: a new grid); the presenting thread does the same with the pictures. So no two are closer than a hundredth less than the rate allows, and no one has to say whether the screen has a variable refresh. MAILBOX, so it does not tear on a fixed screen. The input is read just in time (`input_soon`), which it is not at UNCAPPED and VRR.
- **The order**: from the lowest to the highest rate on this screen, then CUSTOM, then UNCAPPED. MONITOR shows the exact rate (59.94).
- **AUTO on Linux**: the name of the screen's own rate (`fps 0`) there, with what made the Deck even ([[screen-rate]], [[present-thread]]). The other fixed rates stay as they were.

## Invariants

- CUSTOM is the same on every system. The user, 2026-12-30: "The "Custom" setting can work the same way on the deck as the cap on my desktop or any other PC, it doesn't need to be any different. People may use the deck with an external display, so we still want to preserve the functionality of other caps, we just want to offer whatever deck-specific functionality we found was giving us good frame pacing perviously under "Auto"."
- At CUSTOM `kz_refresh_ns` is 0, or the presenting thread on Linux keeps to the screen's refreshes all the same.
- The label is one leave, not a count: the engine's blank writes 1, the queue takes it back. A blank without a frame waiting is a leave in hand, and the next frame goes at once.

## Interactions

- FRAMES AHEAD AUTO is 1 here (2 only at UNCAPPED and VRR). FRAME RESERVE works as at a fixed rate.
- Another limiter at about the same rate (RTSS): two clocks drift against each other, as at VRR.

## Evidence

- `tests/settings`: 39 checks of the number, the file and the order at 60, 59.94, 90, 144, 240 Hz: 0 wrong (2026-12-30).
- A model against the grid of our fixed rates (`tools/k2xcapsim.py`): the same where the cap is held; 1 % low 154 to 188 where 237 is a little too heavy, 97 to 144 where it is much too heavy.
- Steam Deck: runs and keeps its beat of 60 in the release build. PC: not yet run in the game.

## History and pitfalls

- 2026-12-30: built (1797788). A late frame moved the beat for good at first: on the Steam Deck 58.8 and 59.4 frames a second at 60, 4.5 % of the frames off by over 2 ms. Since e1dfe73 it catches up. First thought of as following the screen on the Deck; the user put that right (Invariants).
- It was said here that at our fixed rates a late picture waits for the next place. Read again: only one that is late by more than 0.6 of a step does (`beat_for`), a smaller delay is shown at once and the next is back on the grid, so closer to it.
