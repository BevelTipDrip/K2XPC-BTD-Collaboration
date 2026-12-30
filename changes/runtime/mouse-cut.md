---
id: mouse-cut
title: "KZ_MOUSE_CUT, KZ_MOUSE_READER: each picture shows one frame's time of the mouse, read by a thread of its own"
digest: "hand(): all that arrived (tick, shot). hand_shown(): the even cut (camera), one answer a frame. No window calls in a frame: a fast mouse slows them."
chapter: ahead
plain: "Pans juddered on even pictures, because each showed whatever mouse movement had arrived when the game asked. Now every picture gets the movement of exactly one frame's time."
gain: "a steady pan at 237: pictures off by over 1 ms of movement 22.9 % → 0.1 %, worst 1 % 5.5 → 1.2 pixels; the hand 1.3 ms older, 3.2 where the card is full"
area: runtime
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/mouse_path.h
  - runtime/src/kbm.cpp
  - runtime/src/tick.cpp
  - runtime/src/gpu/audit.cpp
  - tests/mouse/test.cpp
symbols:
  - hand
  - hand_shown
  - reader_main
  - mouse_event
  - late_turn
  - vehicle_view
settings:
  - KZ_MOUSE_CUT
  - KZ_MOUSE_READER
tests:
  - tests/mouse
docs:
  - data/mouse-window-2026-12-29.txt
issues:
  - "[[mouse-window]]"
depends_on: []
related:
  - "[[even-clock]]"
  - "[[frames-ahead]]"
  - "[[present-thread]]"
checked: 2026-12-29
---
## What it does

The user, 2026-12-29: ""frames ahead" can introduce a feeling of judder when panning", "mouse inputs are batched between each reading of the input, wouldn't you still potentially have a big variance in input windows?" and "It's worth checking the MediEvil documentation on mouse input, because we dealt with to his before."

- **The path** (`MousePath`): the totals after each report with their time, two seconds of a mouse with 8,000 reports a second, read without a lock. Between two points by proportion; more than 2 ms apart, the hand was at rest and moved in the last millisecond.
- **The cut** (`EvenCut`): while pictures come at a pace (`kz_pace_us`: a limiter, a FRAME RATE of its own) the hand counts up to a moment one frame after the last. It lies as late as it can: no later than the newest report at the second worst of the last 256 askings; quickly back where reports are missing, slowly forward again. No pace or a hitch: all that has arrived.
- **The reader** (`KZ_MOUSE_READER=1`, after MediEvil's): one look a millisecond at most, everything in one `GetRawInputBuffer`; buttons and wheel are posted to the window's thread. `=2`: `RIDEV_NOLEGACY` while the game has the mouse. In releases for Windows 2.
- **F8 of the recorder** is asked for on a thread of its own; it was one `GetAsyncKeyState` in every frame on the queue thread.

## Invariants

- The view shows the engine's state plus (hand_shown - the hand at the tick): so the tick may take newer or older counts than the picture without a jump. Whoever shows something asks `hand_shown`, whoever changes the engine asks `hand`.
- `hand_shown` gives one answer a frame (`kz_frame_no`, counted at the scheduler's start), but no older than 8 ms, should a loop not come by there.
- No calls into Windows' window part (keys, window size, foreground, messages) on the main, queue or presenting thread in a frame.
- The gyroscope is not evened: between its samples it knows no past.

## Interactions

- [[frames-ahead]] 1 at UNCAPPED: evened too, but half a frame older. FRAME RATE of its own: the cut goes by the moment after `input_soon`'s wait.
- [[present-thread]]: without it there is no pace, and the cut does nothing.

## Evidence

- `tests/mouse/run.sh`: 60, 120, 237 fps, 1,000 and 8,000 reports, frames even or in pairs, with and without hitches: worst 1 % 0.18 to 0.20 ms, none over 1 ms, nothing lost. As it was: 1.5 to 1.8, in pairs 5 to 16.
- **In the game (d390a63, [data](../../docs/data/mouse-window-2026-12-29.txt)), a steady pan of 1,000 reports a second at 237: pictures off by over 1 ms of movement 22.9 to 0.1 %, the worst 1 % 5.5 to 1.2 pixels.** 2 ahead: none and 0.8; FRAME RATE 120: none and 0.2. The hand 1.3 ms older in a light view, 3.2 (middle) where the card is full now and then.
- **Verified by the user** (2026-12-30, f00bb63, a mouse of 8,000 reports, VRR 237, 2 ahead, no reserve): "that looks like it worked. I turned off the RTSS cap, everything felt pretty great to me." The cut was on in 99 to 100 % of the pictures with the mouse moving.
- Buttons, wheel, menus, Alt+Tab tried with real input through Windows.
- Suites without the game (d2521c7): text, controllers, renderer in nine variants passed.

## History and pitfalls

- **2026-12-29, the user's session behind RTSS: "it was very uneven".** The pace came and went with the limiter's hold in a scene that did not reach 237, and a cut that switches is worse than none (35 % off, 13 without, 7 always on). Since ebe808f the pace holds while pictures come regularly. The script had not shown it: our own limiter counts as holding always. Test behind RTSS, and in a scene that is too heavy for the limit.
- 2026-12-29: the first form missed the newest report for some 20 pictures whenever the card was full for a moment and frames began sooner. Tuned by playing recorded times back with the recorded pace; with a made-up constant pace the same replay blamed the wrong thing.
- 2026-12-29: first planned as reading at the frame's start alone; with 1,000 reports 4 or 5 fall into a frame then, and it would have added the tick's time on slow processors.
- To compare: `k2xhand.py` tells from one recording how even the windows are and how even they would have been without the cut.
