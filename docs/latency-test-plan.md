# Test plan: input to screen, and frame pacing, the author's K2XPC 1.1.4 against ours

**Since then (2027-01-02):** the delay was measured with `tools/k2xe2e.py`, not with the `k2xlatency.py` planned below, which was wrong for those runs
([data](data/upstream-1.3.1-2027-01-01.txt), 3). Where it stands: [input-latency](../issues/input-latency.md).

Written 2026-12-29. Nothing was built or run for it. "Ours" is `test/even-beat` ccbce64, on the author's 1.1.2.
Every statement about behaviour is marked: **[code]** read in the code (file:line; "his" = `upstream/main`, else ours), **[meas]** measured (source), **[infer]** concluded or assumed, not checked.
"From old recordings" = worked out for this plan from finished `.pace` files in `captures/auto`; no new run.

## 1. What was found first, because it changes the plan

1. **At a fixed rate, two frames ahead and the just-in-time wait work against each other.** `input_soon()` always waits for the *next* blank (gcm.cpp:111 [code]). With `KZ_FRAMES_AHEAD=2` that blank lets an *older* frame go. From old recordings [meas]: after the game's last step
   three frames still leave the queue, at 2.7, 19.3 and 35.8 ms (60 fps, the same in pb-60, 60b, 60c) and at 2.5, 10.8, 19.1 ms (120 fps); under RTSS at 237 only one, at 2.0 ms (pc-rtss). So a new frame has two whole periods in front of it, and its input is read one period too
   early: 16.7 ms at 60, 8.3 at 120, 4.2 at 237 [infer; the marks of section 2 will show it]. **Every fixed-rate run of ours so far had this.** It is likely the largest single thing to win back.
2. **The author's build can slip into the same state** [infer from code, his gcm.cpp too]: if the game reaches the camera of the next frame before the blank of this one, the wait aims too early, the frame is counted as "late", and the margin grows (to 3 ms), which makes it more likely. `KZ_JIT_LOG=1` shows it: many "late" lines, margin 3.00.
3. **"The next refresh after the call" is the wrong refresh at 237.** From old recordings [meas]: a refresh event comes 4.7 to 5.3 ms after *every* call at 60, 120, 200 and 237 fps (98.8 to 100 % of the frames within 4.4 to 6.0 ms). At 237 there is also one 0.5 to 0.9 ms after the call: it belongs to the frame before.
   So the event marks the *end* of a frame's way onto the panel (about 4.2 ms), not its start [infer; if not, the shift is still the same for every variant]. `k2xseen.py` takes the first event: right frame at 60 and 120, the one before at 237, jumping between both at 200 (the "99 %: 5.01 ms" of pb-own and pb-rfx is that). **Delays at 237 in our tables cannot be compared with those at 60 or 120: 4.2 ms apart.** (Checked and corrected the same day, script and data file.)
4. **`k2xseen.py`'s matching of steps and frames cannot be trusted at a fixed rate**: it needs uneven frames; at 60 fps the best three shifts have 0.60, 0.59, 0.58 [meas]. The marks give each frame's identity by counting instead.
5. **With our presenting thread the author's last mark is missing**: the recorder returns before it (vk.cpp:764; the marks are in 765 and 766 [code]); rows 1 of `KZ_PACE_LOG` stand in for it. And our *player* build leaves out `KZ_LATENCY`, `KZ_PRESENT_LOG`, `KZ_PACE_LOG` and `KZ_JIT_LOG` altogether (`include/kz/player.h`:10, 12 [code]): the test build must be made without `KZ_PLAYER`. The package `test-beat` (b0c3d24; only Linux changes since) is such a one and holds the marks.
6. The menu's rates are the author's *clock* in both builds (gcm.cpp:139 to 167, unchanged but for a note of the time [code]). So at 60 "his cap" and "our cap" are the same cap; ours only adds a presenting thread and a beat behind it. "Our cap" is really a rate he does not offer (237), or `KZ_CAP`.
7. 1.1.3 and 1.1.4 changed nothing in presenting, the input wait or display following (`git diff v1.1.2 upstream/main`: vk.cpp, input.cpp, display_sync.cpp none; gcm.cpp only a pixel count; kbm.cpp one line [code]). So ours on 1.1.2 may stand against his 1.1.4; a merge first would touch some 14 conflicting places (trial merge, read only).

8. **Added after the first runs: flip k shows the input read before setflip k - 1, not k** (pictures, 0.998; data/input-latency-2026-12-29.txt). k2xlatency.py counts so. Finding 2 above is confirmed in his build: one frame waits in the queue all the time at 60; in ours with one frame ahead, too.

## 2. The chain that is measured

All times are the same clock (QPC). His marks are raw ticks of 100 ns, ours (`gcm_time_ns`) and Python's `perf_counter_ns` are nanoseconds.

| # | Moment | His 1.1.4, unchanged | Ours |
|---|---|---|---|
| 1 | mouse movement reaches the game | `lat input`, kbm.cpp:116 (first movement after 0.3 s of rest) | the same |
| 2 | **input is read for a frame** | the first `lat view` or `lat cam` after a `lat setflip`, kbm.cpp:391, 436; right behind `input_soon` | the same |
| 3 | the game is done with the frame | `lat setflip`, gcm.cpp:382 | gcm.cpp:464 |
| 4 | last commands reached | `lat flip`, gcm.cpp:191 | gcm.cpp:200 |
| 5 | present call | `present`, vk.cpp:520 (`KZ_PRESENT_LOG=1`); `lat present` after it returns, :521 | `KZ_PACE_LOG` rows 1 (vk.cpp:584: the time of 4, and of the call) |
| 6 | the card is done | PresentMon: `QPCTime` + `msUntilRenderComplete`. He calls *before* the card is done (his vk.cpp:518 to 521 [code]) | before the call: the fence is waited for, vk.cpp:575 |
| 7 | the frame's own refresh event | a small recorder *outside* the game | the same recorder; `KZ_PACE_LOG` rows 2 to check it |
| 8 | **shown** | event less 4.2 ms (first line; the middle of the screen 2.1 ms later) | the same |

- The k-th `lat setflip` is the k-th `lat flip`; a frame is linked by count, never by likeness. Own event: the first one at least 2.5 ms after 5 or 6, whichever is later.
- His own `refresh` lines do not help here: with G-Sync he stops looking after 256 blanks (display_sync.cpp:79 to 84 [code]; "its refresh is variable" in pb-60.log [meas]).
- PresentMon's "displayed" is the moment the card is done on this PC, not the refresh (present-thread-2026-12-28.txt [meas]): used only for that. Its click-to-photon figure takes the next present after a click, not the frame that holds it [infer]: not used.
- **Not measured:** USB and mouse (at most 1 ms), Windows' way to the game, the panel's own response. Same for both builds. A script's movement (`KZ_KBM_LIVE`) enters at mark 1, behind Windows.

Numbers from it, for each view:
- **Input to screen**: for every 0.1 ms of the view, an input that arrives then is read at the next mark 2 whose frame is really shown, and seen at its mark 8. Mean, and the worst 10, 5, 1 and 0.1 %. This holds the wait for the next read (up to a whole period), which "delay per frame" hides.
- **Read to screen** per frame (2 to 8), the same percentiles; and 2 to 4, to compare with the author's published 5.0 ms at 60 and 4.7 at 120 (INPUT.md:73, 1440p, Corinth Sands [meas, his PC]).
- **Age of the picture on screen over time**, repeats included (as `read/latency.py` does on the Deck).
- **Pacing**: 1 % and 0.1 % low of the calls and of the refreshes, longest frame; and *evenness*: time between two shown frames against time between their two input reads (share off by over 0.25 and over 1 ms). It works in both builds. The game's own step exists only in ours.

**Keys are another matter.** Only turning the view is read per frame. Moving and firing wait for the game's 15 Hz tick, 0 to 67 ms, and movement is then a blend of two ticks (INPUT.md:39 to 43). That is the same in both builds and larger than all else here. So a key press
is not used for the comparison; one run of each build (K, below) shows its size once. On the user's question: for the view, the input already enters at the last place before the frame is worked out; only the *moment* can be better. For keys the place is the tick, and that would be work of its own.

## 3. Variants

PERF = our performance switches as in `k2xplay.py` (`ALL`) without `KZ_FRAMES_AHEAD` and `KZ_PRESENT_THREAD`. RTSS closed except in C0. All switches below exist and were checked in the code, but for the two marked *new*.

| Id | The user's no. | Build and switches | What it is |
|---|---|---|---|
| V1 | 1 | his 1.1.4, `KZ_FPS=60`; also `0` (MONITOR, 240) and `-1` (UNCAPPED) | nothing else set |
| V2 | 2 | PERF, `KZ_FRAMES_AHEAD=1 KZ_PRESENT_THREAD=0 KZ_POST_AT_ONCE=0 KZ_FPS=60` | his cap and hand-off, our speed. The even clock is off by itself: only a presenting thread sets it (vk.cpp:583) |
| V3 | 3 | PERF, `KZ_FRAMES_AHEAD=1 KZ_PRESENT_THREAD=1 KZ_PRESENT_RESERVE=0 KZ_POST_AT_ONCE=1 KZ_BEAT=2`, `KZ_FPS=60` or `237` | the nearest honest "our cap, no added delay": what is left is the beat's margin, 1 ms (`KZ_BEAT_MARGIN`). **It is also a Reflex of our own: the rate is held before the input is read** |
| V3c | 3 | as V3 but `KZ_FPS=-1 KZ_CAP=237`, no beat | our other cap: holds the finished frame, input long read (no just-in-time wait at UNCAPPED, gcm.cpp:97) |
| V4 | 4 | as V3 but `KZ_FRAMES_AHEAD=2 KZ_PRESENT_RESERVE=1` | the steadiest there is at a fixed rate |
| V5 | 5 | PERF, `KZ_FRAMES_AHEAD=1 KZ_PRESENT_THREAD=1 KZ_PRESENT_RESERVE=0 KZ_FPS=-1 KZ_CAP=224 KZ_REFLEX=2` (*new*) | Reflex where it belongs, see section 6 |
| S1 to S4 | 6 | V4 at 237 with one change each: `KZ_FRAMES_AHEAD=1`; `KZ_PRESENT_RESERVE=0`; `KZ_BEAT_MARGIN=0.3`; `KZ_EVEN_CLOCK=0` (*new*) | the price and use of each item. V3 is all of them |
| C0 | - | what the user plays: PERF, `KZ_FRAMES_AHEAD=2 KZ_PRESENT_THREAD=1 KZ_FPS=-1`, RTSS 237 | today's state |
| C1 | - | V1 at 60 with `KZ_JIT=0` | must bring back his 13.7 ms instead of 5.0, or our reading is wrong |
| C2, C3 | - | V3 at 60 with `KZ_BEAT=1 KZ_BEAT_AT=2` and `=5` | a known change: exactly 3 ms more |
| P0, P1 | - | his main with only #150 (`rework/even-frames` 8cb44ac), `KZ_PRESENT_THREAD=0` and `=1` | the very thing the argument is about, in one program |
| K | - | V1 and V3, single shots with the mouse button | the size of the tick's delay |

**What cannot be combined [code]:** `KZ_BEAT` does nothing at UNCAPPED (gcm.cpp:164 gives no blank); `KZ_CAP` and `KZ_REFLEX` do nothing at a fixed rate (vk.cpp:578); reserve, beat, cap and Reflex do nothing without `KZ_PRESENT_THREAD=1`; `KZ_BEAT=3`, `KZ_LEAD`, `KZ_ARRIVE`, `KZ_LEAVE_OUT`, `KZ_PACE_SHOWN` are for Linux
(3 acts as 2 on Windows). His build ends with an error at `KZ_FPS=237`: only the menu's rates and 240 (his port_settings.cpp:64). So **"Reflex and a beat" does not exist, and neither does "his build at 237" without RTSS.**

**How the just-in-time wait gets on with the rest [code, infer]:** it aims at the blank that starts the queue's work and knows nothing of what comes after. The beat (2) and waiting for the card only add their time behind it; they use the same clock, so they do not drift. A reserve adds nothing with `KZ_BEAT=2`, as a frame leaves before the next
is there (pn-1: 2.2 ms from last commands to call [meas]), but a period with `KZ_BEAT=1`, which misses its grid place by the time the card needs. Only `KZ_FRAMES_AHEAD=2` upsets it. Made right (section 6), the wait takes the second frame away again: time in hand between reading input and showing it *is* delay.

## 4. Frame rates, scenes, length

| Rate | Why | His build | Scene (`K2X_SAVE`) |
|---|---|---|---|
| **60** | the fair one: a menu rate that both hold | uncapped 0.1 % lows of 88, 76, 74 fps standing, turning, shooting (1.1.2, pull-requests-2026-12-28.txt [meas]); 75 is already on the edge | `heavy-level2` |
| **the highest each can do** | what a player gets | UNCAPPED (112 to 167 fps there) and MONITOR; ours 237 | `heavy-level2` |
| 120, only if the two above disagree | the highest menu rate he can hold somewhere | not at `heavy-level2`; at the machine gun's save 167 / 155 uncapped (small-prs [meas]) | `route-spikes` |

- **Views:** `flick`, standing in the heavy view with short mouse flicks at random gaps of 0.5 to 0.9 s (*new*, for marks 1 to 2 and the pictures), and `fire`, as `k2xauto.py` has it. Turning only if one of the two surprises.
- **Length:** the worst 0.1 % needs some 10,000 frames for ten in the tail. 237: 45 s a view. 60: 90 s a view, both views together 10,800. Where fewer than ten frames are in the tail, the worst ten are named instead of a "0.1 %".
- **One run a setup.** Noise is read inside a run (first half against second). A repeat only where the difference between two variants is less than twice that. A run costs its views and some 40 s [meas: 71 s for 2 x 16 s, 99 s for 3 x 20 s].
- Same settings file in both (4K, MSAA 2, detail 250 %, INPUT DELAY REDUCED, borderless). SHADOW DISTANCE, new in 1.1.4, stays at ORIGINAL.

## 5. Order, and when to stop

RTSS closed (its hook works without a limit too), no overlay, no builds, agents or packing, the PC free. Every launch needs the user's go. About 25 launches, some 75 minutes.

| Step | Runs | Goes on if | Else |
|---|---|---|---|
| A. Is the measure right? (7 short) | his build once to warm its shader store; pictures (`KZ_SHOT=1`, 20 s) with his build and with V4 at 60; C1; C2, C3; V1 at 60 with no marks but `KZ_FRAMES` | the counted frame is the one that shows the turn in 95 % of the flicks; C1 less V1 is 7 to 11 ms; C3 less C2 is 3.0 +- 0.3; marks change the lows by under 2 % | repair the reader; nothing else is run |
| B. 60 fps (4) | V1, V2, V3, V4, all with `KZ_JIT_LOG=1` | always | if V4's input is *not* a period older than V3's, finding 1 is wrong: stop and look |
| C. The highest (5) | V1 UNCAPPED, V1 MONITOR, V3 237, V4 237, C0 | always | a variant with over 0.5 % of its frames longer than 1.5 periods is labelled "does not hold it" and keeps out of the same-rate table |
| D. Claw back (4 or 5) | S1 to S4, V3c | - | an item that saves under 0.5 ms in the mean and under 1 ms in the worst 1 % is left as it is |
| E. The argument (2 or 4) | P0, P1 at 60; and at an outside cap, which is what #150 is made for, only if the user allows RTSS there | - | at 60 alone it may show no difference at all; then only the outside cap can settle it |
| F. Built after that | input wait that knows the frames ahead; V5 | build V5 only if V3 at 237 still lets a frame wait over 1 ms for the card | leave Reflex out: V3 does it already |
| G. If open | 120 at `route-spikes` (V1, V3); K; repeats | - | - |

Stop at once if a run is not in front, the screen was off, a person touched the PC, RTSS is found running, or the game's rate differs from the set one by over 0.2 %.

**Changed after the user read it (2026-12-29):** "I don't know if their version actually can hold 60 FPS with their limiter". So nothing is taken for granted: before B, V1 runs at 60 *and* 120 with his own limiter, and its 1 % and 0.1 % low, longest frame and evenness are given first. Both cases are reported: a rate both hold, and 120, where he does not.
A build that does not hold the rate keeps its delay figures, but they include the held pictures (input to screen, age of the picture), and never stand alone. Known so far (1.1.2, second level, no limiter, 1 % / 0.1 % low): eight cores 81 to 93 / 72 to 88, six cores 82 to 91 / 74 to 85; ours 180 to 210 / 128 to 197 and 147 to 160 / 135 to 149
(pull-request-1.1.2). With RTSS at 120: 109 / 105 at an easier place, 90 / 79 at Corinth Sands (small-prs-2026-12-28.txt). At 60 with his own limiter on this PC: not measured. One pair more, V1 and V3 at 120 on six cores (`KZ_AFFINITY=FFF`), for "people who could not hold 60 may hold 120 now".

**Expected, written down before (so that it can be wrong):** at 60 V1 = V2 within 1 ms; V3 1 to 3 ms later than V1, far more even; V4 about 17 ms worse. At 237 V3 beats V1 UNCAPPED by most of a slow frame (8 ms); V4 costs some 4 ms more than V3.

## 6. What has to be built first, smallest first

| # | What | Where | Size |
|---|---|---|---|
| 1 | Recorder of the refresh events outside both games, times kept in memory. Check: beside our build it must agree with `KZ_PACE_LOG` rows 2 to 0.1 ms; `D3DKMTGetScanLine` can show whether the event is the end of a picture | new `kb/tools/k2xrefresh.py` | small, no game build |
| 2 | Reader: joins marks, PresentMon and events by count; the numbers of section 2 | new `kb/tools/k2xlatency.py` | medium |
| 3 | View `flick` with random gaps (and in the list of views that do not turn round); starts 1 and PresentMon | `kb/tools/k2xauto.py`, `run()` | small |
| 4 | Package of plain 1.1.4, no change to the code | `K2XPC-upstream` | a build |
| 5 | `present` and `lat present` in our presenting thread, only for a table with nothing but his words. #150 (8cb44ac) has them already, so P0 and P1 need no change, only a package | vk.cpp, `presenter_for_limiter`, round the call (580, 581), as in 8cb44ac `presenter_main` | 2 lines |
| 6 | `KZ_EVEN_CLOCK=0` | tick.cpp, `sub_0066D468` (52) | 1 line |
| 7 | The wait aims at the blank that lets *this* frame go: count frames asked for against blanks that let one go; and `late` counted for the right frame. **Worth offering to the author if his build shows it too** | gcm.cpp, `input_soon` (106), `jit_blank` (99), `jit_game_flip` (105) | small |
| 8 | The same wait at UNCAPPED when our `KZ_CAP` or RTSS holds, taking the limiter's rhythm as the blank: would help the way the user plays now | gcm.cpp `jit_on`; the time from vk.cpp:578 to 583 | medium |
| 9 | **Reflex that means something.** Today's sleeps in the presenting thread after the frame is finished (`lag_hold`, vk.cpp:578): 16.8 to 19.4 ms from last commands to call [meas], so it cannot save delay. Needed: sleep in `input_soon` before the camera reads; one number for a frame from there to the present (today `lag_id` counts presents only); the marks "simulation", "input sample", "render submit", not only "present"; the sleep kept away from a swapchain being replaced (`swap_create`) | gcm.cpp `input_soon`, `_cellGcmSetFlipCommand`; rsx_backend.h; vk.cpp `record`, `presenter_for_limiter`, `swap_create` | largest |

Variant 5 as wished, "Reflex *and* the steadiest", contradicts itself: Reflex keeps the queue empty, steadiness here comes from something in it. So it is run with no reserve, and once more with one only if its lows are worse than V4's. **1 to 4 are enough for steps A to C and S1 to S3**: three Python programs and one package of his 1.1.4; `test-beat` serves as ours.

## 7. What could make it wrong, and how that is seen

| Danger | Check |
|---|---|
| The marks cost time: 5 to 8 lines a frame, each written at once; about 1,500 a second at 237 | through a pipe in both builds (then ours also writes at once, runtime.cpp:30 [code]); step A with and without. `KZ_PRESENT_LOG` alone (2 lines) left 237 / 236 fps lows (wh-8a [meas]) |
| His call comes before the card is done, so a naive reading flatters him by up to a frame | mark 6 from PresentMon, for him always |
| PresentMon needs administrator rights and misses or adds rows | count against `present` lines; under 0.1 % may differ |
| 60 fps on a 240 Hz panel: the monitor repeats pictures by itself (1.4 to 2.0 refreshes a frame [meas]) | own event by its place after the call, not "one event a frame" |
| The view, the fight or the settings differ | `me .. looking` line, one picture a view, the settings file kept with each run; `fire` only for tails, `flick` decides |
| New shaders in play | the warming run; no "pipeline" stalls in the log |
| The scripted mouse moves in lumps (its clock steps by some 15 ms [code: kbm.cpp:877ff]) | flicks are timed from the first count that arrives; the phase against the frames must come out evenly spread |
| Flicks favour one phase; percentiles of a few hundred flicks | flicks only prove the link; the percentiles come from every frame |
| Something set in the driver (low latency mode, V-Sync, frame limit) | noted once, unchanged, the same for all |

## 8. What settles the argument with the author, either way

He says #150 "adds a frame of delay". Shown side by side, one table at the *same* rate and one at *the highest each can do*, with the worst values in it and never only one of the tables:
- **He is right** if P1 less P0 is 0.8 of a period or more in "input to screen" at the same rate. For the form offered, with one frame in reserve under an outside cap, that is as good as shown: 9.7 to 15.2 ms at 237, 1.3 periods, from the game's step on (present-thread-2026-12-28.txt [meas]). Our own text of #150 says so too. Then: off by default, with the figure in the menu text.
- **He is wrong in general** if P1 with `KZ_PRESENT_RESERVE=0`, or V3, stays within a quarter of a period of V1 at the same rate and is clearly more even (1 % and 0.1 % lows, share off by over 1 ms). Then the delay is the reserve's, not the thread's. (V4 less V3 is about `KZ_FRAMES_AHEAD`, which is not in #150: kept out of this.)
- **Speed outweighs it** only if V4 at 237 is quicker than V1 at its highest, in the mean *and* the worst 1 %. It is a different claim ("faster in all") and is worded as one: it is owed to PERF, not to #150.
- **Against us:** V3 at 60 more than 2 ms behind V1; or V1 as even as V3 at 60; or finding 1 confirmed (then our fixed rates were a frame slower than his until number 7 is in, and that is told as it is).
- Credible to him because: his released code unchanged, his own marks, C1 reproducing his published gain, the refresh recorder outside both games, raw logs and reader given along.

## 9. Steam Deck: his build at 30 against ours at 60 (later, the user's go)

- **Marks:** 1 to 4 exist in both Linux builds; "shown" = `vkWaitForPresent` (rows 4). His build needs the small patch on `test/deck-plain` (seen.h and 16 lines in vk.cpp); vk.cpp is the same in 1.1.4, so it fits. Not measured: Steam Input, gamescope to the panel.
- **D1** his 1.1.4, FRAME RATE 30. **D2** ours, 60, as the app starts now (`KZ_BEAT=3 KZ_LEAD=9 KZ_ARRIVE=14 KZ_PRESENT_RESERVE=0 KZ_LEAVE_OUT=2`, one frame ahead). **D3** ours at 30, the same switches: tells what the rate does and what our hand-off does. His at 60 is known not to hold: 43 to 51 shown a second (hd-up [meas]).
- The Deck's limit at 60, overlay off, automatic clock, 1280x800, MSAA 2; views still with flicks, turning, shooting, 120 s each, so 10,800 frames at 30 for the three together. Order D1, D2, D3, D1 again (its misses change from minute to minute, 5 to 17 [meas]).
- **Not certain beforehand that we win by far.** At 30 his just-in-time wait works and gamescope's queue stays empty, which is when his hand-off is quick (16.9 ms from last commands to screen in hd-up, ours 19 [meas]). What is sure is the wait for the next read: 16.7 ms on average at 30, 8.3 at 60, at worst 33 and 17. So give "input to screen" with that wait, and read to screen beside it.
- Settled for us if D2 is below D1 in the mean and the worst 1 % *and* D2 holds 60; if D3 is no better than D1, the gain is the frame rate's alone, and that is what is said.
