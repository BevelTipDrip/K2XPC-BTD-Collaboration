---
id: tick-spread
title: "KZ_TICK_SPREAD=16: the parts of a logic tick spread over the frames to the next"
digest: "Holds back the tick's 2nd part and physics steps, by frames; with KZ_MIND_START (on) the 2nd part waits 28 ms, not 16. Never while F24A48 is 0."
chapter: often
plain: "The game's logic runs 15 times a second, in four pieces that were spread over 67 ms on the console. At 240 fps they fell into frames right after one another. Now they are spread over the time until the next tick."
gain: "long frames 7.2 → 3.9 a second, 1 % low 178 → 188 fps"
area: runtime
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/tick.cpp
symbols:
  - sub_002578D0
  - sub_00255028
settings:
  - KZ_TICK_SPREAD
tests: []
docs:
  - data/tick-spread-2026-12-24.txt
issues:
  - "[[main-thread-waits]]"
depends_on: []
related:
  - "[[frames-ahead]]"
  - "[[decals-first]]"
  - "[[main-waits]]"
  - "[[queue-stages]]"
  - "[[soldiers-apart]]"
checked: 2027-01-02
---
## What it does

The game's logic runs in ticks, 15 a second, and the scheduler (sub_002578D0, once a frame) works through each in pieces:

| Piece | How the engine knows it is to do | At 30 fps | At 240 fps | With `KZ_TICK_SPREAD=16` |
|---|---|---|---|---|
| the tick (sub_00253FB8), with the update of all objects | the time (+176, us) has reached +296 (s) | 0 ms | 0 | 0 |
| a second part of the logic (call at 257D8C) | the byte +288 | 33 | 4 | 16 |
| first physics step, 1/30 s (sub_004E6CD0) | the word +336, steps done since the tick, is 0 | 33 | 4 | 32 |
| second physics step | +336 is 1 | 67, right before the next tick | 8 | 48 |

**With [[soldiers-apart]] (on by itself since c0caa59) the second part waits for 28 ms, not 16,** comes in pieces, and the physics steps come after the last of them. The table is for this switch alone.

At 240 fps that was 5.9 ms of extra main-thread work in three frames in a row, then ten frames without any. When the next tick is due, the scheduler first does all that is missing, in the same order: a later piece is
something the engine is made for.

The hook on sub_00255028 (called right before the scheduler looks at the tick) hides a piece that is to wait: +288 as 0, +336 as 2. After the scheduler both hold their real values again. The time is the clock's, not the game's.

## Invariants

- **While soldiers are left no physics step begins** (`minds_left`, [[soldiers-apart]]), whatever its own time: the order is tick, soldiers, first step, second.
- **Nothing may be left when the next tick is due**: the scheduler does it in the same frame as the tick. So a piece's place is counted from frame start to frame start with half a frame's grace, and it waits only as long as enough frames are
  left (`left`, `s.length`). Three pieces need three frames: below some 45 frames a second they come together, as without this. Watch "N ticks, M of them after catching up" in the log: M should be next to nothing at any frame rate.
- **Nothing is held back while the word at F24A48 is 0.** It points to Havok's snapshot of the world that ray queries search. A physics step throws it away at its start (sub_00508098) and the next is made after it, so a new world has none
  until its first step. The queries of the first tick are built one frame later (sub_00509148) and read through that pointer.
- When the tick is due (the scheduler's own comparison, in floats), nothing is hidden: else the tick would come with a piece missing. The log says so if it ever happens.
- Only for the call from the main loop (return address 25D6A4). sub_00258B80 calls the scheduler too and is left alone.

## Interactions

- [[soldiers-apart]] hangs in this hook (`minds_go`) and takes the place of the second part's 16 ms.
- It pays because the main thread has time in hand in ordinary frames ([[decals-first]], [[frames-ahead]]): each piece now meets a rested lead.
- The second part of the logic runs up to 16 ms after the tick (28 with the soldiers' switch), not 4: later than upstream at high frame rates, earlier than on the console. Input is read in the tick itself, which has not moved.

## Evidence

**On 1.1.0 with [[decals-first]] and [[particles-before]] (two runs each, [data](../../docs/data/series-second-half-2026-12-24.txt)):** Corinth Sands towards the smoke 192 to 198 fps, 1 % / 0.1 % low 156 / 146 to 161 / 154; second level nothing.
[Data](../../docs/data/tick-spread-2026-12-24.txt). Two pairs of runs, the second in the other order, 35 s a view, all switches of [[decals-first]]'s "all" in each.

| smoky | without (two runs) | with (two runs) |
|---|---|---|
| 1 % / 0.1 % low, before the limiter | 178 / 158, 179 / 154 fps | 187 / 162, 188 / 171 |
| frame to frame p99, before the limiter | 2.23, 2.16 ms | 1.97, 1.92 |
| frames 0.8 ms over the middle | 7.4, 7.0 a second | 3.9, 3.9 |
| 1 % low, presents | 220, 217 fps | 227, 229 |
| frame to frame p99, presents | 0.61, 0.66 ms | 0.40, 0.23 |

- Light view: 209 / 191 and 208 / 190 without, 209 / 193 and 210 / 199 with: no clear difference, presents flat.
- By place in the tick (smoky, tk-0a against tk-1a): 96 of 258 long frames started right at the first physics step without it; with it the frames of the logic part and of both steps have no more than any other.
- 15 ticks a second as before; 4 and 5 of 900 ticks began with a piece still missing.
- No flashing and as many draws (`tools/k2xflash.py`), pictures as they should be; SPURS suite with and without 0 failed (it does not run this).

## History and pitfalls

- 2026-12-24: found by sorting the long frames by their place in the tick. Built, run, merged into `work`.
- First version: crash in the menu's scene, at the first tick of the first world (read through 0 in sub_00509148). Holding back only the logic part ran; only the steps crashed; all but the first 30 ticks ran. Then the pointer was found.
- **A listing that drops lines misleads:** `fnr.sh` leaves out lines with xer_ca, and with them the subtraction that makes +336 "steps done" and not "steps to do".
- On in the versions the user has played since 2026-12-26; not looked at by itself. To look at: bodies and debris that physics moves, doors, lifts, vehicles.
- **2026-12-28: at 60 frames a second it did the opposite of what it is for.** Waiting until 16, 32 and 48 ms after the *end* of the tick, each part missed its frame, and the last physics step fell into the frame of the next tick: 896 of 900
  ticks on the Steam Deck at 60, 2,791 of 3,600 in the user's session there; 4 of 900 at 237, which is all that had been looked at. dodoflump said it from reading the code (pull request 133: "At 30 to 60 fps that pushes work into the same frame
  as the next tick"). Corrected on `feature/tick-frames`: on the PC at 60, 887 to 4 of 900,
  frame to frame p99 15.2 to 2.9 ms ([data](../../docs/data/tick-at-60-2026-12-28.txt)).
