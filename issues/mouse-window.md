---
id: mouse-window
kind: issue
title: "Pans judder on even pictures: the mouse is read at uneven moments"
state: open
priority: high
opened: 2026-12-29
updated: 2026-12-29
cards:
  - "[[frames-ahead]]"
  - "[[present-thread]]"
issues:
  - "[[even-pace]]"
  - "[[input-latency]]"
docs:
  - data/mouse-window-2026-12-29.txt
---
## Now (2026-12-29)

**The user, after 37 minutes with every setting:** "it seems like "frames ahead" can introduce a feeling of judder when panning, the reserve seems to help motion consistency when panning the camera." And: "I thought 100% reserve with 0 frames running ahead was generally the smoothes in pans, though I still saw some judder, and I imagine it's from the frames that tick. [...] For some reason 2 frames ahead is smoother than 1."

**How the window is set** (read in the code by an agent, checked): a picture holds every count that has arrived when the main thread works out the camera (`late_turn` calls `hand()`, kbm.cpp), so from the reading of the frame before to this one. No time stamps, no scaling by a frame's time. The game's clock goes by the pace of the pictures ([[even-clock]]), the mouse does not.

- **1 ahead at UNCAPPED:** frames start in pairs, 0.6 and 8.2 ms apart: the label comes early in every second frame only.
- **0 and 2 ahead:** they start evenly, but the pieces of the 15 Hz tick run before the reading: 0.1 to 0.3 ms after the start usually, 1.5 to 1.7 in the tick's frame, 0.5 to 1.4 in every fourth ([[tick-spread]]). So the user's guess about the tick is right.
- **The reserve** evens little on this side: with 2 ahead starts off by over 0.5 ms in 10 % without and 7 % with 100 %. 0 ahead with 100 %: 2.3 %, where the user ended up. 0 without: only 4 s of it, no verdict.
- At a FRAME RATE of its own the reading waits for its moment (`input_soon`) and is even with 2 ahead (120: 90 % within 0.04 ms).
- Controllers the same: the stick's way is asked for at the same moment.

## To do, in this order

1. **Take the sample at the start of the frame**, before the tick's pieces (`sub_002578D0`, tick.cpp), for the tick and `late_turn` alike, wherever `input_soon` did not wait for this frame (behind RTSS it practically does not at MONITOR either, so not by `jit_on()`). 0.1 to 0.3 ms older, 1.7 in the tick's frame.
2. **Cut at the game's even clock:** reports with their time, the way worked out for the moment the clock stands at. Also for 1 ahead and a full card. Some 2 ms older.
3. AUTO at UNCAPPED: 0 ahead with the whole reserve, not 2 without: about the same delay (13.1 + 3.8 against 17.3 ms, the first is a sum, not measured). First the explosion.
4. 1 at UNCAPPED: out of the menu, or the label made regular.

To compare on equal terms (UNCAPPED, RTSS 237, one level of detail, a steady pan, with the marks of the reading): 0 and 2 ahead, each with the reserve OFF and at 100 %. No recording has readings with a reserve yet.

How to tell: the sample's time as a mark for k2xlatency.py; and a pan at constant speed, the view's step per picture against the picture's time. The scripted mouse goes in lumps of 15 ms (kbm.cpp:909): to be put right first.

## Ruled out

- Reading again before the draw lists: still "now", and visibility, the hidden objects and the weapon have the first camera.
- MediEvil has no answer to take over: its mouse is read once a frame, unstamped; its work item on pans is open.

## Evidence

[Data](../docs/data/mouse-window-2026-12-29.txt).

## Timeline

- 2026-12-29: opened.
