---
id: mouse-window
kind: issue
title: "Pans judder on even pictures: the mouse is read at uneven moments"
state: done
priority: high
opened: 2026-12-29
updated: 2027-01-02
cards:
  - "[[mouse-cut]]"
  - "[[frames-ahead]]"
  - "[[present-thread]]"
issues:
  - "[[even-pace]]"
  - "[[input-latency]]"
docs:
  - data/mouse-window-2026-12-29.txt
---
## Now (2027-01-02): done

Built as [[mouse-cut]] (points 1 and 2 below) and verified by the user on 2026-12-30: "that looks like it worked" (the card has the whole of it). On by itself in our releases.
Left over: after a disturbance the cut lags up to 9 ms behind and catches up within 5 s ([[input-latency]]); the gyroscope; points 3 and 4 below were not done.

## Before (2026-12-29)

**The user, after 37 minutes with every setting:** "it seems like "frames ahead" can introduce a feeling of judder when panning, the reserve seems to help motion consistency when panning the camera." And: "I thought 100% reserve with 0 frames running ahead was generally the smoothes in pans, though I still saw some judder, and I imagine it's from the frames that tick. [...] For some reason 2 frames ahead is smoother than 1."

**How the window is set** (read in the code by an agent, checked): a picture holds every count that has arrived when the main thread works out the camera (`late_turn` calls `hand()`, kbm.cpp), so from the reading of the frame before to this one. No time stamps, no scaling by a frame's time. The game's clock goes by the pace of the pictures ([[even-clock]]), the mouse does not.

- **1 ahead at UNCAPPED:** frames start in pairs, 0.6 and 8.2 ms apart: the label comes early in every second frame only.
- **0 and 2 ahead:** they start evenly, but the pieces of the 15 Hz tick run before the reading: 0.1 to 0.3 ms after the start usually, 1.5 to 1.7 in the tick's frame, 0.5 to 1.4 in every fourth ([[tick-spread]]). So the user's guess about the tick is right.
- **The reserve** evens little on this side: with 2 ahead starts off by over 0.5 ms in 10 % without and 7 % with 100 %. 0 ahead with 100 %: 2.3 %, where the user ended up. 0 without: only 4 s of it, no verdict.
- At a FRAME RATE of its own the reading waits for its moment (`input_soon`) and is even with 2 ahead (120: 90 % within 0.04 ms).
- Controllers the same: the stick's way is asked for at the same moment.

**Built** (d2521c7, release/btd-0.1; [[mouse-cut]]): 1 and 2 below. By script with 1,000 reports a second (the user's wish: "Try testing it with a script that runs at 1000hz first"): off by over 1 ms 22.9 to 0.1 %. To try with the user's own hand, RTSS or another limiter on (without one there is no pace and no cut): about 20 s of a steady pan with it and without (`k2xplay.py --release`, and `--also KZ_MOUSE_CUT=0,KZ_MOUSE_READER=0`), the same place and settings; then `k2xhand.py`.

**2026-12-30: the user is content with it** (VRR 237, 2 ahead, no reserve). Left: 4 below, the gyroscope, the Deck.

## To do, in this order

1. **A reader of its own for the mouse** as in MediEvil: message-only window, normal priority, at most one wake-up a millisecond, all reports in one batch, each batch's time and running totals in a ring. Ordinary mouse messages off while playing (menus need them).
2. **Cut at an even time:** each frame gets the way between two moments one frame's pace apart, while the pictures come at a pace (`kz_pace_us`), by proportion inside a batch; else all that has arrived, as now. The tick takes the same cut. Calculated for a pan of 90 degrees a second: worst 1 % of the pictures 0.4 to 0.5 pixels off, 5.2 (8,000 Hz) and 6.7 (1,000 Hz) as it is; some 1 ms older.
   Not the sample at the frame's start alone, which came first here: with 1,000 Hz 2.3 pixels stay, as 4 or 5 reports fall into a frame (the user: "mouse inputs are batched between each reading of the input, wouldn't you still potentially have a big variance in input windows?"), and on slow processors the tick's time is added.
3. AUTO at UNCAPPED: 0 ahead with the whole reserve, not 2 without: about the same delay (13.1 + 3.8 against 17.3 ms, the first is a sum, not measured). First the explosion.
4. 1 at UNCAPPED: out of the menu, or the label made regular.

To compare on equal terms (UNCAPPED, RTSS 237, one level of detail, a steady pan, with the marks of the reading): 0 and 2 ahead, each with the reserve OFF and at 100 %. No recording has readings with a reserve yet.

How to tell: the sample's time as a mark for k2xlatency.py; and a pan at constant speed, the view's step per picture against the picture's time. The scripted mouse goes in lumps of 15 ms (kbm.cpp:909): to be put right first.

## What the user's other ports know (read 2026-12-29, after the user: "It's worth checking the MediEvil documentation on mouse input, because we dealt with to his before.")

- **MediEvil, study-delta-time-alternation:** "cut the movement at evenly spaced times using the 1 ms batch timestamps, splitting the straddling batch (<= ~1 ms latency)"; smoothing windows cost 30 to 50 % of the window. Not built there; the game's time step is evened (dt-bank), as here.
- **MGS2, mouse-input 3.6: built and measured.** Every report with its time and the totals after it, 16,384 of them; the look takes the totals of the moment the last Present returned, between two reports by proportion where they are 2 ms apart or less. A sample 7 to 10 ms late no longer moved the picture; the counts a frame 7 to 9 instead of 4 to 12.
- **MGS2 3.11, an 8,000 Hz mouse:** a wake-up for each report at the highest priority made frame starts about three times as uneven, and calls into Windows' window part (keys, window size, input) on the render thread took 20 to 30 times as long. Put right by a reader of its own: normal priority, one wake-up a millisecond at most, everything waiting in one
  `GetRawInputBuffer`, and none of those calls in a frame. MediEvil has the same reader.
- **K2XPC does what was wrong there:** `WM_INPUT` on the window's thread at `THREAD_PRIORITY_HIGHEST` (vk.cpp, window_main), a wake-up for each report, and Windows' ordinary mouse messages beside it (no `RIDEV_NOLEGACY`). **The user's mouse sends 8,000 a second.** No test by script ever had a real mouse moving, so what that costs is not known.

## Ruled out

- Reading again before the draw lists: still "now", and visibility, the hidden objects and the weapon have the first camera.
- (An agent had written here that MediEvil has no answer to take over. Wrong: see "What the user's other ports know".)

## Evidence

[Data](../docs/data/mouse-window-2026-12-29.txt).

## Timeline

- 2026-12-29: opened.
- 2027-01-02: closed, in a review of all notes.
