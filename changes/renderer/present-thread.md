---
id: present-thread
title: "KZ_PRESENT_THREAD=1: a thread of its own presents and sleeps in the limiter"
digest: "The card must be done with a frame before the call: RTSS draws its overlay in it, on the second queue, unsynchronised. It sleeps: never under queue_mutex."
chapter: waits
plain: "At a frame limit the thread that sends work to the graphics card slept in the limiter, and the work lay there. Now another thread presents and sleeps, and the next frame is made meanwhile."
gain: "At RTSS's 237: present calls 1 % / 0.1 % low 212 to 218 / 195 to 214, now 237 / 236 in every view; the game's steps uneven by 0.06 to 0.24 ms, now 0.01"
area: renderer
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/150)
files:
  - runtime/src/gpu/vk.cpp
symbols:
  - presenter_for_limiter
  - pace_take
settings:
  - KZ_PRESENT_THREAD
  - KZ_PRESENT_RESERVE
  - KZ_CAP
  - KZ_BEAT
  - KZ_BEAT_AT
  - KZ_BEAT_MARGIN
  - KZ_LEAVE_OUT
  - KZ_LEAD
  - KZ_REFLEX
  - KZ_QUEUE_LOW
  - KZ_EVEN_PACE
  - KZ_LOCK
  - KZ_PACE_SHOWN
tests: []
docs:
  - data/cap-fight-2026-12-27.txt
  - data/present-thread-2026-12-28.txt
issues:
  - even-pace
depends_on: []
related:
  - post-at-once
  - frames-ahead
checked: 2027-01-02
---
## What it does

The recorder made the present call and slept in it: RTSS (Reflex mode) hands the frame over first and holds the thread after that. Twelve batches of the next frame lay there until it woke, the card began then, and each frame's time showed on
the screen. MediEvil's inline-present is the model ("present on the vblank thread": the thread that sleeps is not one that draws). Here: `presenter_for_limiter`, with what `KZ_EVEN_PACE` has for the swapchain (images taken ahead, a second queue,
our work at low priority, the driver's threads raised), but no pace of its own: it calls as soon as it comes back. `KZ_PRESENT_RESERVE` done frames wait behind it (1; 0 is 3.8 ms less delay, and off by over 0.25 ms in 0.2 to 4 % of the frames, not 0.2 to 0.7). `KZ_CAP=fps`: it holds the frames itself, for cards without such a limiter.

While the limiter holds (4 calls in a row over 0.5 ms) the game's clocks go by the mean time between returns (`kz_pace_us`, tick.cpp).

## Invariants

- `present_alone`: with only one queue in the family (AMD, Intel; NVIDIA has 16) the call holds `queue_mutex`. **With our own limiter that costs nothing (237.0 / 236.4), as it sleeps outside of the call; with one that sleeps inside of it (RTSS) 1 % low 173, and 203 with
  `KZ_PRESENT_THREAD=0`** (2027-01-02, one queue forced on the 4090). Do not switch the thread off by itself for such cards: our limiter, the beat at a fixed FRAME RATE and the reserve live in it, and [[post-at-once]] needs it. They are to use the limiter of the game.
- `to_show` keeps the frame in the call until it returns: the recorder may take an image while no more than the reserve wait behind it. Swapchain of 4 images and one more with a reserve.
- Not together with `KZ_EVEN_PACE`: that one wins.

- **The frame's fence is waited for before the call.** An overlay that hooks the present call (RTSS) draws into the image there, on the queue it is given, and does not wait for `sem_render`: with two queues it raced with our own last draws
  (Vulkan's checker: WRITE_RACING_WRITE). With one done frame in reserve this wait takes no time.

## Interactions

- What the table sets: `KZ_BEAT` 2 on Windows and 3 on Linux, `KZ_PRESENT_RESERVE=auto` (the menu decides); on Linux also `KZ_LEAD=auto` and `KZ_LEAVE_OUT=2`. `KZ_QUEUE_LOW` (our work at low priority) is on for NVIDIA cards without being asked. `KZ_LOCK` and `KZ_PACE_SHOWN` are for tests.
- [[post-at-once]]: with it all of a frame but its last batch is done while the limiter sleeps.
- [[frames-ahead]]: each adds a frame of delay.

## In the menu (854ec61, 2026-12-29; in the releases since 0.1.0)

The user: "I think it's worth adding both to the game options. Reserve can be either 25, 50, 75, or 100% of the refresh rate, and fixed time can either be auto, or adjusted in 1ms increments."

- **FRAME RESERVE** (AUTO, OFF, 25, 50, 75, 100 % of a frame's time). Behind a limiter outside: the recorder gets its next image that much before the call in progress returns (`place_free`). At a rate of the game's own on Windows: the beat's margin. On Linux: how long before the call the frames are done (`choose`).
  AUTO: none at UNCAPPED, 1 ms on Windows, 5 ms on Linux. `KZ_PRESENT_RESERVE` = 0, 1 (a frame) or per cent overrides it, `auto` leaves it to the menu; not set (development): a frame, as before.
- **LEAD BEFORE REFRESH** (Linux: AUTO 9 ms, 1 to 20). A length of its own, not one of the refresh: the compositor needs it in ms. No such row on Windows: with a variable refresh there is no moment to lead.
- **Found on the way, in a simulation** (`tools/linux/deck/read/simreserve.py`): a frame could belong to a refresh it is always a little too late for, up to 0.6 of one, and then went at once at any place: after a stutter with 50 and 75 %, and **at 90 Hz with 9 + 5 ms from the start**. `line_right` puts it one refresh later for good. 1,296 combinations of 45 to
  120 Hz, reserve, lead and stutters: all at the wait that was asked for. The user had asked about 90 Hz the same evening; measured on the Deck it still is not.

- **FRAME RESERVE AUTO: a quarter of a frame, at most 4 ms** (9ed2aa7, 2026-12-30; before 1 ms). At 60 with G-Sync 8 of 11,877 pictures were off by over 0.5 ms and the monitor changed 8 times between one and two refreshes a picture, which the user saw as flicker; now 0 and 1 ([data](../../docs/data/fixed-refresh-60-2026-12-30.txt)).
- **FRAME RATE: VRR** (f00bb63; verified by the user on 2026-12-30: "everything felt pretty great to me"; 1 % / 0.1 % low 204 to 231 / 188 to 226 in play, no two calls closer than the screen can show): `kz_vrr_ns`, a least time from one picture to the next (240 Hz: 1 / 237 s), held by this thread; the engine runs as at UNCAPPED. Our other rates are a grid, on which a late picture waits for the next place: right for a fixed refresh, wrong for a variable one (the user: our cap "break[s] on vrr").

## Evidence

[Data](../../docs/data/present-thread-2026-12-28.txt). In `work` and in the play command since 2026-12-28. The user had played both forms: "both run quite good, the "middle" one [none in reserve] was smooth when I was actually in-game, with only a small blip here or there."

## History and pitfalls

- 2026-12-28: the monitor's refreshes (KZ_PACE_LOG) and PresentMon's msBetweenDisplayChange are not the same: the latter is the moment the card is done. At 240 Hz refreshes cannot follow each other faster than 4.17 ms, which evens out part of
  the jitter. Judge by the game's step against the refresh that shows it.
- **2026-12-28, for cards with one queue that can draw** (`feature/present-compute`, this PC only; the user: "Can we set up a build to use the computer queue so it works on other GPUs?"): the picture is handed to a family for computing that can present. On Windows an overlay (RTSS or NVIDIA's) draws in the call against the rules of such a queue and the card is lost, so there only on request; on Linux by itself, to be tried on the Deck (`tools/linux/deck/AppRun-test`: each start takes the next of three ways, `VK_GOOGLE_display_timing` tells when a frame was shown). With one queue and RTSS the thread does harm: 149 / 143 fps instead of 237 / 236.
- **2026-12-28, on the Steam Deck it helps with one queue** ([data](../../docs/data/deck-presenting-2026-12-28.txt), automatic runs): first level at 60, frames shown more than 2 ms off 4.1 to 0.5 % standing, 3.5 to 1.2 % turning; 1 % low of what is shown 41 to 56 and 30 to 54 fps. A queue for computing brings nothing more there, as gamescope does not sleep in the call. So: on Linux on with one queue too, on Windows with one queue off, and the way over a compute queue is not needed. Open: at 30 fps turning was worse with it (8.2 against 2.7 %, one run).
- **2026-12-29, for a fixed FRAME RATE** (`test/even-beat`, this PC only; the user: "There is definitely something in the chain that is being handed over unevenly"): without a limiter the call came when the card was done, on the PC off by over 0.25 ms in 56 to 90 % of the frames. `KZ_BEAT=1` calls at the blank and `KZ_BEAT_AT` ms: 0.0 to 0.2 %, but two frames of delay. `KZ_BEAT=2` with `KZ_PRESENT_RESERVE=0` finds its own moment: 0.5 to 1.3 %, some 3 ms of delay. `KZ_REFLEX=1`: at UNCAPPED the driver holds the frames, NVIDIA Reflex (0.2 to 0.7 %, no better than `KZ_CAP`) or AMD Anti-Lag 2 (never run). On the Deck the calls are as even, but its screen shows no difference.
- **2026-12-29, the Deck's spikes in a still view** (the user: "intermittent spikes on the frametime graph that were big enough to make it to the display"): the compositor misses a refresh (its own log says so), the queue in front of the screen is one longer then, and some 65 ms later the game is held for a frame. `KZ_LEAVE_OUT=2` (test/even-beat, Linux, fixed FRAME RATE): a frame with two waiting before it is drawn, but not handed over. No echo in 19 repeats, 17 ms less delay. The repeat itself stays.
- 2026-12-29 (test/even-beat 7d11222, Linux): **`KZ_BEAT=3`: the call has a fixed place before the screen's own refresh, `KZ_LEAD` ms (9)**, as the user proposed ("actively syncing to the display"). The self-adjusting beat (2) slipped by 6 ms while turning and took 25 s to come back: 19 of 21 repeats lay there. Now 8 repeats in nine minutes, standing, turning and shooting; the call 7.0 to 7.3 ms before the picture. Against the author's hand-off in the same build: 19 to 20 ms from the last commands to the screen instead of 30, 0.9 repeats a minute instead of 7.3. [Data](../../docs/data/deck-pacing-2026-12-28.txt), "AGAINST THE AUTHOR'S HAND-OFF".
