---
id: ahead-auto
title: "FRAMES AHEAD on AUTO: 2 on the Steam Deck while the chip needs most of a frame's time (KZ_AHEAD_TIGHT)"
digest: "Where frames follow the screen, 1 ahead misses refreshes once the card needs over 70 % of a frame. Even frames before delay (the user): 2 at once, back late."
chapter: ahead
plain: "On a full Steam Deck at 80 Hz some pictures came a refresh late. AUTO now keeps one more frame in hand while the graphics chip is nearly full, and lets it go when there is room again."
gain: "Steam Deck, the way to the bridge at 80 Hz: 133 missed refreshes without it (one run), 23, 55 and 29 with it: to be confirmed"
area: renderer
status: active
default: mixed
origin: ours
upstream: no
files:
  - runtime/src/gpu/state.cpp
  - runtime/src/port_settings.cpp
  - runtime/src/runtime.h
symbols:
  - card_look
  - frames_auto
settings:
  - KZ_AHEAD_TIGHT
tests: []
docs:
  - data/skin-groups-2026-12-31.txt
  - steam-deck.md
issues:
  - "[[deck-pacing]]"
depends_on:
  - "[[frames-ahead]]"
related:
  - "[[screen-rate]]"
  - "[[input-wait]]"
checked: 2027-01-02
---

# FRAMES AHEAD on AUTO, by what the chip has to do

## What it does

Once a second the queue thread divides the card's time for a frame (its own timestamps, `stat_gpu_ns`) by the time a frame has. Over 70 % for two seconds, or over 80 % once: AUTO is 2 frames ahead. Under 62 % for 30 s: 1 again. The menu
shows which: AUTO (2). Only where the frames keep to the screen's refreshes (`kz_refresh_ns`: Linux), and only at AUTO: a number chosen in the menu stays. In the table of defaults for Linux; Windows is as before.

## Invariants

- **Even frames come before delay.** The user, 2026-12-31: "The input latency here is a non issue, holding a stable 80 FPS is way more impactful on player experience than saving a few miliseconds of latency." So when in doubt 2.
- The share is of the time a frame has, never the card's load: with an automatic clock that stands at 99 % at 60 Hz with nothing missed.

## Interactions

- On by itself on Linux only (`KZ_AHEAD_TIGHT=70`).
- The Deck's own frame limit makes every picture wait its turn, 25 ms, whatever is chosen here: [steam-deck](../../docs/steam-deck.md).
- [[input-wait]] with 4 ms to spare does not help at 80 Hz: 174 missed on the way to the bridge, 133 without.

## Evidence

[Data](../../docs/data/skin-groups-2026-12-31.txt).

- **The way to the bridge at 80 Hz, 64 s, refreshes without a new picture: 133 before; 23, 55 and 29 with it** (2 chosen in the menu: 20). It went to 2 a second into play. What is left lies where the Deck stands at its 15 W.
- The way back to 1, cut scenes, loading, no screen known: `tools/linux/deck/aheadtest.py`, 16 cases with made-up frames, 0 wrong. In the game it was not seen: no scene at hand was light enough for half a minute.
- Renderer tests on the PC: 762 checks, 0 failures. Windows: the switch is not set there.
- Not tried: 60 and 90 Hz with this build.
- Where 70 comes from: 54 stretches of 15 s at 60 Hz with 1 ahead and the card at 50 to 70 %: nothing missed in the middle. At 75 to 85 % at 80 Hz: 3 to 31.

## History and pitfalls

- 2026-12-31: I first took the pictures for "hardly done" when they were called for. Wrong: the presenting thread waits until the card is done with a picture before it calls. They were done and in time, and the screen showed them a refresh later. Why is not
  known; that one more frame in hand helps is measured.
