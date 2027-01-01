---
id: physics-lock
title: "KZ_PHYSICS_LOCK: the lock of Havok's job queue, taken natively: who waits stops nobody"
digest: "Draw a number only when it is served at once. The words stay the library's: the game's own thread draws and waits beside us. Off for recordings and checks."
chapter: waits
plain: "The physics' workers queue for their next job with numbered tickets. If one in the queue was interrupted by another program, everybody behind it waited. Now nobody draws a ticket before it is their turn."
gain: "Steam Deck with four busy programs beside the game: waits of the main thread for the physics over 4 ms halved, the longest 14 and 23 to 7 and 10 ms; without them nothing to see"
area: spurs
status: active
default: on
origin: ours
upstream: no
files:
  - runtime/src/sync_lock.h
  - runtime/src/sync_native.cpp
  - tests/lock/test.cpp
symbols:
  - sync_lock::lock
settings:
  - KZ_PHYSICS_LOCK
tests:
  - tests/lock/run.sh
docs: []
issues:
  - "[[deck-battle]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[physics-native]]"
  - "[[physics-awake]]"
  - "[[physics-tasks]]"
checked: 2027-01-01
---
## What it does

The user, 2027-01-01: "#2 is the "correct" fix in my opinion, so I'd go for that": the queue of the physics' jobs and its lock natively. This is the lock.

Each of the physics' three programs (elf00, elf01, elf04) has the same functions of the PS3's library: lock (elf01 126E8, elf00 172D8, elf04 15540), unlock (128B8), wait for a signal (12528), add (12628), take several signals (123B0). The lock is four bytes: who is served now, and the number the next one draws. Everybody draws and waits until it is served.

- Natively a number is drawn only when it is served at once (both halves equal), else the worker looks for some 20 us and then sleeps until the line changes. It can lose its core while it waits, and nobody notices.
- Giving the lock back stays translated: it changes the line's version, which wakes the sleepers.
- While the lock is held the program copies the queue's head (0x60 bytes) in, chooses a job (elf01 11970) and copies the head back: still translated.

## Invariants

- The two halves mean what the library means: the game's own thread takes the same lock, by drawing a number.
- Not when a job is recorded, checked or played from a tape (`t.tape`, `t.undo`, `t.guard`, `t.touch`): those need the program's own loads and stores.
- Afterwards no reservation is held, as after the original's last conditional store.

## Interactions

- [[physics-awake]] is about the signal "there is work", a line 0x180 behind the lock: waiting there is mostly rightful, there is nothing to do.

## Evidence

Before it, on the Deck, from recordings of the user's fight (`tools/linux/deck/read/locks.py`): the physics' programs wait in front of the lock for 2.3 % of their time, 8 times for over 1 ms in 113 s; with four busy programs beside the game for over 15 %, 1,326 times. So it is not dear; it is what turns an interruption into a stall.

tests/lock (PC, held for some 4 us, four workers and a thread that does it the old way, other programs on all 16 cores), old against native: 99 % of the waits under 690 and 32 to 46 us, half as many again turns, over 1 ms half as often. Nobody is in there together, in some 14 million turns.

**The Deck, the user's fight, four busy programs beside the game** (branch feature/physics-lock 0ff4a75, 2027-01-01; pk-off1, pk-off2, pk-on1, pk-on2; read/locks.py, mainlong.py, shown.py), off against on:

| | off | on |
|---|---|---|
| in front of the lock (both queues), s in 113 | 6.6, 7.1 | 1.5, 1.7 |
| of these over 1 ms | 2,268, 2,412 | 247, 317 |
| the main thread waits for the physics over 4 ms | 429, 477 | 211, 236 |
| the longest of these, ms | 14.0, 23.1 | 7.3, 10.3 |
| all runs of the three programs, s | 30.5, 32.5 | 24.4, 24.7 |
| refreshes without a new picture | 667, 738 | 700, 636 |

So the stalls are half as many and half as long, but the pictures are not saved by it: four programs on whole cores take the time from everything.
Without them (pk-calm1): no wait over 4 ms, 9 refreshes missed (2, 2 and 25 with the old lock), the programs 15.3 s, not 16.6 (on-new1).
PC, the explosion at 237 (pk-blast, pk-held): no error; 3 frames over 5 ms in the first, long before the explosion and while files were copied; none in the second.

**How long it is held** (branch test/lock-held, only on this PC; pk-held1, the fight on the Deck without load): 190,001 times in 113 s, 3.4 us on average, 13 % of them over 6.4 us, 0.1 % over 51 us. In all 0.65 s, some 0.07 ms a frame: more than that the rest of the queue (elf01 11970 and what it calls, some 650 instructions and a part for each kind of job) cannot bring. Not written anew for that.

## History and pitfalls

- Looking for 5 us before sleeping was too short: in the quiet round two waits of over 1 ms; 20 us none.
