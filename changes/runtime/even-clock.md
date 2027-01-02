---
id: even-clock
title: "The game's clock goes by the pace of the frames that are shown (sub_0066D468), and never ahead of the real time"
digest: "A step is min(real, pace + (real - 1.5 pace) / 10): half a frame behind on average. Ahead of the real time the next step would be negative: time runs backwards."
chapter: ahead
plain: "When frames are shown evenly, the game's time has to go on just as evenly, or what moves does so unevenly on an even picture. After a hitch that clock could get ahead of the real time and then step back."
gain: "-"
area: runtime
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/150)
files:
  - runtime/src/tick.cpp
  - runtime/src/gpu/vk.cpp
symbols:
  - sub_0066D468
  - kz_pace_us
settings: []
tests: []
docs: []
issues:
  - "[[even-pace]]"
depends_on: []
related:
  - "[[present-thread]]"
  - "[[tick-spread]]"
checked: 2026-12-28
---
## What it does

Once a frame each of the scheduler's two clocks goes on by the time since it was last asked. While frames are shown at an even pace (`kz_pace_us`, set by the thread that presents), the step is that pace instead, corrected by a tenth of what
the clock is further behind the real time than half a frame. Stopped clocks, fixed steps and hitches of more than four frames are left as they are.

## Invariants

- The clock is never put past the real time (`std::min(real, ..)`).

## Interactions

- [[present-thread]] sets the pace while a limiter or `KZ_CAP` holds. In pull request 150 the same stands in `ppu_native.cpp` (`clock_even`) and still has the fault.

## Evidence

- Found by dodoflump, reading the code (2026-12-28, at night, pull request 133): "After a hitch, `clock_even` can put the clock's last time ahead of real time, so the next step comes out negative." By hand: pace 16.7 ms, frames of 3 ms after a hitch: each
  puts the clock 12 ms ahead, the second one's step is negative. Not forced in the game.

## History and pitfalls

- 2026-12-28: corrected on `feature/tick-frames`.
