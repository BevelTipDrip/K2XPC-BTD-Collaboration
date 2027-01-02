---
id: input-latency
kind: issue
title: "From the hand to the screen: how late a turn is seen, the author's build against ours, and what of it we can win back"
state: open
priority: high
opened: 2026-12-29
updated: 2027-01-02
cards:
  - "[[present-thread]]"
  - "[[frames-ahead]]"
  - "[[even-clock]]"
  - "[[mouse-cut]]"
  - "[[input-wait]]"
issues:
  - "[[even-pace]]"
  - "[[deck-pacing]]"
  - "[[upstream-contributions]]"
docs:
  - latency-test-plan.md
  - data/input-latency-2026-12-29.txt
  - data/upstream-1.3.1-2027-01-01.txt
  - data/present-mode-2027-01-01.txt
  - data/present-thread-2026-12-28.txt
---
## Now (2027-01-02): measured against 1.3.1 and proven with pictures; one fault of ours is located

- **From the hand to the screen** (PC, 2027-01-01, one run each; [data](../docs/data/upstream-1.3.1-2027-01-01.txt), 3): at VRR 237 ours 22.6 to 23.0 ms in the middle, with FRAMES AHEAD 0 18.4 to 19.1. Ours is far steadier from picture to picture.
  Checked with a program that watches the monitor. **Decided: FRAMES AHEAD AUTO stays** (the user, 2027-01-01: "people can choose to trade latency for better frame pacing if they choose").
- **The tool is `tools/k2xe2e.py`.** `k2xlatency.py` was wrong for these runs, on both sides (why: the same data, 3).
- **To mend: the slow drift at FRAME RATE 60.** After a disturbance our cut of the mouse reports lags 9 ms behind the read and catches up within 5 s; 1.9 ms from then on ([data](../docs/data/present-mode-2027-01-01.txt), 6). It is not the monitor. Nothing
  changed yet. Related: [[presenter-holds-back]].
- **Not measured:** the delay on the Steam Deck with INPUT WAIT at its steps ([[input-wait]]); the variants of the [plan](../docs/latency-test-plan.md) one by one. The user puts even frames before delay, so these wait until asked for.

## Before (2026-12-29)

**Later: the slow drift at FRAME RATE 60** (found 2027-01-01, [data](../docs/data/upstream-1.3.1-2027-01-01.txt), 3): the age of the input moves slowly within 8.6 ms, 1 % to 99 %, not from picture to picture; upstream's within 2.3. The user thinks it is the monitor's variable refresh: "the clocks don't seem to stay in sync, but it's likely not the case in a fixed refresh rate. We can look into it later". To test: the same run (view flick, 60) with G-Sync off and the monitor at 60, against this one; `tools/k2xe2e.py`. **Located (2027-01-01, [data](../docs/data/present-mode-2027-01-01.txt), 6): it is our cut of the mouse reports, not the monitor.** After a disturbance the cut lags 9 ms behind the read and catches up within 5 s; 1.9 ms from then on. G-Sync followed in that run, so a run with it off is not needed for this. Not changed yet.

**The user** asks for a comparison on the desktop, RTSS off: the author's build and cap; his cap with our speed and nothing that adds delay; our cap the same way; our cap at its steadiest; Reflex; and "some of the things that let the CPU run ahead may not be as necessary, we may be able to claw back a lot of latency".
Measured from input to picture, with the worst 10, 5, 1 and 0.1 %. The plan: [latency-test-plan](../docs/latency-test-plan.md). **Built (run since, see Now):** `tools/k2xrefresh.py` (every refresh, from outside of the game), `tools/k2xlatency.py` (the evaluation; `--test`: right on five made-up runs), the view `flick` in `tools/k2xauto.py`, and the package `v114-plain` (the author's 1.1.4, 2dfcf0a, unchanged, with the game code of 1.1.2: nothing changed there).

**First look (2026-12-29, not in quiet yet; [data](../docs/data/input-latency-2026-12-29.txt)):** at 60 with his limiter 52.6 ms from input to screen in the author's 1.1.4 and 51.3 in ours, his uneven (37.8 % of the frames off by over 1 ms, ours 4.0). Proven with pictures: a picture shows the input read one setflip earlier than the marks' order says. And in both builds one more
frame waits in the queue all the time: a whole period to be won. To be measured in quiet, with the variants of the plan.

**The frame in the line is found and gone ([[queue-drain]], 2026-12-29): 50.3 to 33.6 ms at 60, 27.6 to 18.9 at 120, as even as before.** To do: the Deck; the user's own play; then the variants of the plan.

## Found while planning

- The author's fixed rates read the input just in time (`input_soon`, his `docs/INPUT.md`); at UNCAPPED that is off, and the user plays UNCAPPED with RTSS. So the way the user plays reads its input too early.
- With `KZ_FRAMES_AHEAD=2` at a fixed rate that wait aims at the blank of an older frame. Measured in old recordings: one frame more waits in the queue (three leave after the game's last step, at 60 and 120). Inferred: the input is read a whole period too early (16.7 ms at 60, 8.3 at 120, 4.2 at 237). The Deck's runs have one frame ahead.
- **The wait before the read is made for delay, not for evenness (2026-12-30)**: it accepts up to 5 % of frames that miss their beat. The user would rather have the evenness. At 60 no late picture came from it, at 237 while turning 18 of 30 stand beside a missed beat. It is upstream's (1.0.4, 21 December), on by default at every cap. With FRAMES AHEAD 2 one buys back the room it takes. The menu has INPUT WAIT now ([[input-wait]]): 4 ms to spare looks best on the Deck, OFF worst (2026-12-30): [data](../docs/data/frame-pipeline-2026-12-30.txt).
- `KZ_REFLEX=1` sleeps after the input has been read: it cannot save delay. The place for it is `input_soon`.
- Only turning the view is read per frame. Moving and firing wait for the game's 15 Hz tick (0 to 67 ms) in every build.
- Our delays at 237 were 4.2 ms too short (k2xseen.py took the refresh of the frame before); corrected in the data file. The differences stay.
- "The game's step to the screen" on the Deck may be a frame off as a whole (two frames leave after the last step); between two runs with the same number ahead the difference holds, and so does "last commands to the screen".

- PresentMon is not needed for "the card is done" at 60 and 120: with G-Sync the refresh event follows it, and k2xlatency.py finds the gap between two frames' events. His own "done" lines exist only on Linux.
- The user, 2026-12-29: "my PC has the detail turned up to 250%, so the gap between the two versions may very well be *larger*. They even mentioned this in the PRs they accepted that the improvement were under sold." So the comparison names the detail level, and one pair at his default (100 %) would show what most players get. And: "my processor has 3D cache, but
  we made improvements that should help slower CPUs with less cache even more than mine": the Deck (4 cores, 4 MB) is the one slower machine measured: 60 held, up to 90 in many places.

## Ruled out

## Evidence

- [Data](../docs/data/present-thread-2026-12-28.txt), "CORRECTION, 2026-12-29".

## Timeline

- 2026-12-29: opened; the plan written.
- 2026-12-29, 13:36: the tools tried in the game; the link between input and picture proven; the queue of one frame found in both builds.
- 2027-01-01: measured against upstream 1.3.1 with k2xe2e.py, checked with pictures; the drift at 60 located.
