---
id: steady-clock
title: "KZ_STEADY_CLOCK=MHz: upstream's STEADY GRAPHICS CLOCK on the Steam Deck with another clock than 1,000 MHz"
digest: "Off by itself in our builds since 0.1.0 (upstream: on, 1,000 MHz in play, set after the level has begun, over what a script or Steam chose before)."
chapter: port
plain: "On the Steam Deck the port can hold the graphics chip at the clock that is right for 30 frames a second. At 60 it needs more now and then; now the clock can be chosen, and in our version the chip's own control is left alone."
gain: "Steam Deck at 60 while shooting, frames off by over 2 ms: 16.1 % at 1,000 MHz, 20.9 automatic, 10.7 at 1,300 (one run each, to be confirmed)"
area: launcher
status: active
default: off
origin: ours
upstream: candidate
files:
  - linux/src/deck_clock.cpp
symbols:
  - MHZ
settings:
  - KZ_STEADY_CLOCK
tests: []
docs: []
issues:
  - "[[even-pace]]"
depends_on: []
related:
  - "[[present-thread]]"
  - "[[release-defaults]]"
checked: 2027-01-02
---
## What it does

Upstream's option (setup screen; on by default there, **off in our builds**: `deck_clock_on`) sets the graphics clock through SteamOS's service while a mission is played, and gives it back in menus and at the end. `KZ_STEADY_CLOCK=0` or `1` overrides the choice; now a number from 400 to
1600 is the clock to hold.

## Invariants

- Its author measured 1,000 MHz at 30 frames a second: 800, 1200 and 1500 were worse there. It shares 15 W with the processor, so what is best depends on what the processor needs.

## Interactions

- `tools/linux/deck/deckrun.py` sets a clock for its runs: with `KZ_STEADY_CLOCK=0`, or this option wins.

## Evidence

- [Data](../../docs/data/deck-pacing-2026-12-28.txt): one run each at 60 with a frame in reserve: 1,000, automatic (882 to 1,040) and 1,300 MHz; shooting 16.1, 20.9 and 10.7 % off by over 2 ms. With ten native programs at 1,300: 0.3 %.

## History and pitfalls

- 2026-12-28: all our runs on the Deck until then were at 1,000 MHz, though "automatic" was asked for and written down. The user found it: "The game has a setting that appears to force the deck to 1000mhz on the GPU".
