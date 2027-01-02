---
id: reader-rests
title: "KZ_READER: the thread that reads the commands sleeps while it waits, and compares eight registers at once"
digest: "A fifth of its time was looking for the other thread without a pause, a third comparing registers one by one. Measure by the thread's own time, never by misses."
chapter: often
plain: "The thread that reads the game's drawing commands kept a core busy while it waited for the next thread, and looked at each setting one by one to see whether it had changed. Now it rests while it waits and looks at eight at a time."
gain: "the Steam Deck at the bridge: this thread 5.09 → 2.18 ms of processor time a frame (4.93 and 5.00 in two other runs without it); all threads 49.0 → 45.3: one pair, to be confirmed"
area: renderer
status: active
default: on
origin: ours
upstream: candidate
files:
  - runtime/src/gcm.cpp
  - runtime/src/queue_pipe.h
  - runtime/src/register_copy.h
  - tests/reader/test.cpp
symbols:
  - RegisterCopy::many
  - QueuePipe::wait_for
settings:
  - KZ_READER
tests:
  - tests/reader/run.sh
docs:
  - data/bridge-main-thread-2027-01-01.txt
issues:
  - "[[drawing-thread]]"
  - "[[deck-battle]]"
depends_on:
  - "[[queue-stages]]"
related:
  - "[[less-spinning]]"
checked: 2027-01-01
---
## What it does

`KZ_READER=1`: before the reader waits for a label, the renderer has to be past the last command that writes it (`written_label`, `wait_for`). It looked up to 20,000 times without a pause for that, half a millisecond, before it slept at all. Now it looks 200 times, some 5 us, and then naps 20 us at a time. Linux only: on Windows a nap ends up to half a millisecond late.
`KZ_READER=2`: the reader keeps a copy of the registers and hands on only what changes something. A packet of registers is compared with the copy eight at a time; only those that differ, or are not known yet, go the old way. Whether a packet has any such register is looked up (`before`), not searched.
`KZ_READER=3`: both.

## Invariants

- What is handed on, and its order, is the same to the word: tests/reader puts both ways side by side.
- The wait itself stays: a label is used again and again, and without it the reader sees the value of the time before ([[queue-stages]]).
- `waiting` is set while it naps, as before: the renderer may finish its open batch then.

## Interactions

- On the Deck processor and card share the power, so a thread that looks without a pause takes clock from the card.

## Evidence

- Where the time went, by source line: the very build that ran, built again byte for byte (`perfgpu.sh`, `lines.py`; [data](../../docs/data/bridge-main-thread-2027-01-01.txt), 11).
- Steam Deck, one run each at the bridge (rd-off, rd-on): reader 5.09 to 2.18 ms a frame, all threads 49.0 to 45.3; the others the same. Other runs without it: 4.93 and 5.00. Missed refreshes 125 and 64, which says nothing (38 to 140 for one version).
- tests/reader: 9 million random packets, none different; 1,070 waits between two threads, none too early. With a mistake built in on purpose it fails.

## History and pitfalls

- 2027-01-01: on by default (4d01929; the user: "Yes, you can do all of that"), on GitHub as feature/reader-rests, together with [[sounds-in-turns]] (off).
- 2027-01-01: two other places had been suspected from reading the code, a counter for each command and the store of the read position. Sampled, they are 0.5 and 2 % of the thread.
