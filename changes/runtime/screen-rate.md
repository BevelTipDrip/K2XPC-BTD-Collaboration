---
id: screen-rate
title: "Linux: the game's frame rate follows the screen again after every change of its rate, and at 59 or 62 Hz too"
digest: "A screen that stops answering while its rate changes is asked until it does (9b6a9ce). SDL says 89.887 on the Deck, always: only the kernel's rate counts."
chapter: port
plain: "On the Steam Deck the screen's rate is a slider. When it is not exactly the game's 60, or has been changed four times, game and screen drift against each other, and the picture turns uneven for a while, again and again. Now the game goes along with the screen."
gain: "on a pretended screen 60.003 a second instead of 59.940 after the fourth change; on the Deck with one change no different from before"
area: runtime
status: active
default: mixed
origin: ours
upstream: candidate
files:
  - linux/src/display_sync.cpp
  - runtime/src/gpu/vk.cpp
symbols:
  - display_follow
  - display_next
  - presenter_for_limiter
settings:
  - KZ_ARRIVE
tests:
  - tools/linux/screen/run.sh
docs: []
issues:
  - "[[even-pace]]"
depends_on: []
related:
  - "[[present-thread]]"
  - "[[steady-clock]]"
checked: 2026-12-30
---
## What it does

With a fixed FRAME RATE the engine's blanks come from a timer that upstream moves onto the screen's refreshes (`display_next`). Three changes:

1. A changed rate is looked up at once (within 64 blanks, a second), however often it changes. Before: at every eighth look, some 8 s later, and after the fourth time never again.
2. A rate a twentieth off fits: 60 on a screen of 59 or 62 Hz is 59 or 62 frames a second. And a rate above the screen's becomes the screen's.
3. `KZ_CAP`, our own limiter ([[present-thread]]), holds only at UNCAPPED. At a fixed rate the engine has a clock, and the two drift.

## Invariants

- Never more frames than refreshes with a fixed rate: those too many wait in the queue until it is full, and the engine goes on in fits and starts.
- SDL tells 89.887 Hz in Game Mode whatever the screen does: only the kernel's mode counts.

## Interactions

- On by itself on Linux only, with `KZ_ARRIVE=auto`.
- 60 on a screen of 90 Hz still runs on the timer: a frame stands for one refresh or two, which no clock can make even. The Deck's own limit has to be 60 for 60.
- The engine measures its time step, so 59 or 62 frames a second do not change the game's speed.
- Windows has its own following (`runtime/src/display_sync.cpp`, gcm.cpp `every`), untouched.

## Evidence

- [Data](../../docs/data/deck-pacing-2026-12-28.txt), "THE SAME SESSION AGAINST THE LOG": the user's session. Screen 60 Hz, followed: 1.0 % of the handovers off by over 2 ms. Screen 59 Hz (50 s): 18 %, the game's own frames 40 %. Back at 60: 0.1 %.
- After the fourth look the game's period was 16.6833 ms (the timer) for the last 21,000 frames; the screen's was 16.666.
- `tools/linux/screen/run.sh`: a pretended screen of 90, 60, 62, 59, 60, 50, 60, 90, 60 Hz. The old code does as in the session; the new one is on the screen's rate within a second each time.
- On the Deck (five runs at 60 Hz, one change of the rate at the start): it runs, as even as before the change. A slider moved during play: tried on 2026-12-30, see the last entry below.

## History and pitfalls

- 2026-12-28: found because the user asked: "Can you not see when the setting was changed in the log and where that aligns with the frames?" Until then the unevenness was put down to `KZ_CAP` alone, to the anti-aliasing and to the clock.
- 2026-12-29: **`KZ_ARRIVE=ms`** (test/even-beat): nine of ten frames are to be done so long before the refresh. Upstream aims at 4 to 9 ms, which is too late for gamescope: it chooses the picture 2 to 5 ms before the refresh and takes note of a frame up to 4 ms after the call. 13: 1.2 repeated pictures a minute instead of 11.8 on the Deck, still view.
- 2026-12-29: `KZ_ARRIVE` was held to 85 % of a refresh ("15" was 14.2 ms at 60 Hz; at 90 Hz 0.4 ms before the call). Without that limit since ccbce64 (test/even-beat); 14 with `KZ_BEAT=3`, `KZ_LEAD=9` ([present-thread](../renderer/present-thread.md)). 90 Hz: not measured.
- 2026-12-30: **point 1 above does not hold in play.** The user: AUTO on the Deck "always 90". Their session: four looks, then never again; AUTO at 80 to 101 on a screen of 76 Hz and at 84 on one of 60. The pretended screen of the test never fails a question; the real one seems to while its rate changes ([data](../../docs/data/deck-screen-lost-2026-12-30.txt)). Proposed, not built: start the count again whenever a screen that was followed is lost, and keep looking on that same card.
- 2026-12-30, evening: **mended** (9b6a9ce, release/btd-0.1, local). A lost screen starts the count of looks again, its own card is asked at every look (about once a second) until it answers, and AUTO keeps the last rate known meanwhile. `tools/linux/screen/run.sh` has it now: with `GAP=0.3` (no answer for 0.3 s after a change) the old version keeps to 89.887 for good from the fourth change on, as in the user's session; the new one follows all eight, also with `DARK=1` (no mode either) and after 12 s. On the Deck: the change from 90 to 60 Hz while the game loads is found 0.7 s after the loss (six runs), before 5.7 s after the frames went to the timer (ra-auto). **On the Deck in play** (id-rate, 18:13): nine changes in 65 s (90, 60, 77, 60, 90, 72, 60, 90, 60), each followed again 0.5 to 1.2 s later, 72.0 frames a second at 72 and 60.0 at the last 60. Each change itself stops the picture for some 460 ms: the Deck's doing. A script changes the rate with `gamescopectl debug_set_fps_limit N`; the atom GAMESCOPE_DYNAMIC_REFRESH does nothing any more.
