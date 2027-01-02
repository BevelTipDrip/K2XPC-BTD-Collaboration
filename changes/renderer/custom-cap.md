---
id: custom-cap
title: "FRAME RATE: CUSTOM: any cap to a thousandth, on a beat that gives way to a late frame"
digest: "input_soon goes by the leave that is really next (beat_ahead), never by the mean gap: that locked at 45 of 60. A late frame moves the beat only until caught up."
chapter: ahead
plain: "Players can type their own frame rate cap in the launcher, such as 59.997. A picture that comes late is shown at once, and the beat catches up in small steps, so it suits screens with and without a variable refresh."
gain: "held: as even as a fixed rate (Steam Deck at 60: 60.0, 0.0 % of the pictures off by over 2 ms). Too heavy a cap, in a model: 1 % low 155 → 190"
area: renderer
status: active
default: off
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
  - data/fixed-refresh-60-2026-12-30.txt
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
- **The beat** (`kz_beat_moves`): the queue thread takes the engine's leave (one label, ED18D0). Where it took it more than 0.3 ms late, the vertical blank thread gives the next one 0.9 of a step after that, and so on until the grid is caught up with (more than a step behind: a new grid); the presenting thread keeps pictures 0.99 of a step apart while it catches up. The wait before the camera goes by the leave that is really next (`beat_ahead`). So no two are closer than a hundredth less than the rate allows, and no one has to say whether the screen has a variable refresh. MAILBOX, so it does not tear on a fixed screen. The input is read just in time (`input_soon`), which it is not at UNCAPPED and VRR.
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
- **Steam Deck at 60** (e96a0ee): 60.0 a second, 1 % low 58.6 still and 58.1 turning, none and 0.1 % of the pictures off by over 2 ms: as even as AUTO and the fixed 60. On its own screen 5.2 and 1.9 % repeat all the same, since nothing ties the two clocks together: that is what AUTO is for (0.1 and 0.0 %).
- A model against the grid of our fixed rates (`tools/k2xcapsim.py`): the same where the cap is held; 1 % low 155 to 190 where the card is a little too slow for 237, 128 to 150 where the processor is.
- **PC**, everything at AUTO, one run each, a pan and the smoky view: at 237 the 1 % / 0.1 % low 234 to 235 / 205 to 214, longest 5.1 ms, where VRR has 237 / 233 to 236 and 4.4; from the input to the screen 17.8 to 19.4 ms against 21.7 to 24.1 (1 frame ahead against 2). At 60 as even as the fixed 60, longest 16.7 ms against 17.8. Where 237 is too heavy (MSAA 8) no clear difference to VRR: the smoke differs from run to run by more.
- **A screen with a fixed 60 Hz** (the desktop, G-Sync off): the fixed 60 and CUSTOM 60 and 59.997 gave each refresh exactly one picture, 11,889 of 11,889 at the fixed 60. CUSTOM 59.997 slides by 1 ms in 20 s though Windows names just that rate: on such a screen the rates that follow it are the exact ones.
- The finished packages: Windows at 143.856, 143.8 to 143.9 throughout, longest frame 7.9 ms; the Steam Deck once at AUTO; no error. Not tried: the launcher's text box, the page of the Linux launcher.

## History and pitfalls

- 2026-12-30: built (1797788). A late frame moved the beat for good at first: 58.8 frames a second on the Steam Deck at 60. Then it caught up (e1dfe73), and stood at 45: `input_soon` waited by the mean time between two leaves, which a late one makes longer, so the wait grew, the next frame came later still. A model without that wait had shown nothing. Right since e96a0ee.
- First thought of as following the screen on the Deck; the user put that right (Invariants).
- It was said here that at our fixed rates a late picture waits for the next place. Read again: only one that is late by more than 0.6 of a step does (`beat_for`), a smaller delay is shown at once and the next is back on the grid, so closer to it.
