---
id: idle-looks
title: "KZ_SPINS: an SPU worker without work looks 10 times before it sleeps where there are 8 processors or fewer, not 100"
digest: "10 looks with up to 8 processors, 100 with more (upstream: 20 below 8, 100 from 8 on). Never more: upstream measured longer looking as slower."
chapter: port
plain: "A worker that has nothing to do looks for new work a while before it goes to sleep. On a processor with few cores, as in the Steam Deck, the others need that time more, so it looks a tenth as long there."
gain: "Steam Deck: SPU work 19.3 → 18.6 ms a frame, all threads 128 to 130 → 125.5 million cycles (one run with it, to be confirmed)"
area: spurs
status: active
default: on
origin: ours
upstream: candidate
files:
  - runtime/src/spurs.cpp
symbols:
  - worker_main
settings:
  - KZ_SPINS
tests: []
docs:
  - data/bridge-main-thread-2027-01-01.txt
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[deck-battle]]"
depends_on: []
related:
  - "[[wake-few]]"
  - "[[particles-before]]"
  - "[[reader-rests]]"
checked: 2027-01-02
---
## What it does

Before a worker sleeps (`worker_main`), it looks so many times whether its group's bell has rung, with a short pause each (`spins`). Upstream: 100 times with 8 processors or more, 20 with fewer. Since f495187: 100 with more than 8, 10 with up to 8. `KZ_SPINS=n` sets another number.
Processors are counted as Windows or Linux shows them to the game, two for a core with two threads (`cpu_count`): the Steam Deck has 8.

## Invariants

- The bell's number is read before the worker looks for work, and the sleep waits for that very number (`WaitOnAddress`): a ring in between is not lost, however short the look is.

## Interactions

- It is upstream's switch with another default; there is no entry in the table of defaults.cpp, so `KZ_DEFAULTS=0` does not change it.
- On the Deck processor and card share the power: a worker that looks without a pause takes clock from the card.
- [[wake-few]] (rejected) had one worker watch longer before it sleeps, for another reason.

## Evidence

[Data](../../docs/data/bridge-main-thread-2027-01-01.txt), parts 13 to 15 and 17. Steam Deck, the bridge at 90, one run each.

- By samples the looking was 0.8 of the workers' 19.3 ms a frame (one line of the source).
- `KZ_SPINS=10` alone: SPU work 19.3 to 18.6 ms, all threads 45.3 to 44.6 ms; in cycles 130.5 and 128.2 million a frame in two runs without it, 125.5 with it. Missed refreshes 60 and 64: no difference.
- Together with [[particles-before]] off: SPU work 16.7 ms, 17.4 with only that off.
- Not measured: processors with 8 threads or fewer other than the Deck's. With more than 8 nothing has changed.
- Upstream (docs/STATUS.md): looking longer was slower, 2,000 times 124 fps, 20,000 times 116.

## History and pitfalls

- 2027-01-02: this card. The change itself is of 2027-01-01 and went in under [[particles-before]], so nobody who edited the workers' loop was told of it.
