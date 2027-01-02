---
id: probe-homes
title: "KZ_PROBE_HOMES: a material's light probes keep a few layers of their own"
digest: "A set of textures names the layer. Reuse a layer only when the card is done with it (batch_finished), never by content alone: the key holds the home."
chapter: often
plain: "Each movement of the view changes the light probe of every object. Each new probe got a new place on the card, and every draw with it a new table of its textures. Now they take turns in fixed places, and the tables stay right."
gain: "0.17 ms a frame of the drawing thread while the view turns (PC, second level), 0.49 with every probe new (a replay); Steam Deck at the bridge 0.57: one pair, to be confirmed"
area: renderer
status: active
default: on
origin: ours
upstream: no
files:
  - runtime/src/gpu/texture.cpp
  - runtime/src/gpu/state.cpp
  - runtime/src/gpu/pipeline.cpp
symbols:
  - home_take
  - small_piece
  - texture_home
settings:
  - KZ_PROBE_HOMES
tests:
  - tests/rsx (scenes; KZ_PROBE_HOMES=1)
docs:
  - data/long-ticks-2026-12-31.txt
  - data/bridge-2026-12-31.txt
issues:
  - "[[drawing-thread]]"
  - "[[deck-battle]]"
depends_on:
  - "[[small-textures]]"
related:
  - "[[sets-spread]]"
  - "[[light-probes]]"
checked: 2027-01-01
---
## What it does

The user, 2026-12-31: "Even holding the pointer there and very slightly moving the mouse agitated it." The engine works out a light probe (8x8, wws05) for the way one looks: while the view moves, 100 to 570 a frame are new. [[small-textures]] gave each
new content the next free of 4,096 layers, so each draw with a new probe had a combination of textures that had never been: a new descriptor set, some 0.7 us each.

Now the small textures that are drawn together with the same other textures (`texture_home`: a sum of where those lie and how they are read) have a home: a few layers which they take in turn (`home_take`). The sets that name them stay right, and only the contents
are copied.

## Invariants

- A layer of a home gets new contents only once the card is done with the last batch that read it (`last_batch <= batch_finished()`), stricter than the 100 batches of [[small-textures]].
- The key of the contents has the home in it: two materials never share a layer, or their sets would mix again.
- `small_take` may still give a layer to another home; the old one drops it when it comes to it (`t->home != home`).

## Interactions

- [[sets-spread]]: 16,384 sets are kept; fewer are made now.
- A probe that is drawn with several materials is uploaded once for each: 719 to 911 new ones a frame in the worst case of the replay, 0.3 us each, less than a set.

## Evidence

- Replay of the user's bad direction (bug_20261231_052209) with every probe changed in every frame (branch test/probe-homes, KZ_TEST_SALT): state and passes 1,177 to 690 us a frame, sets made 779 to 64.
- Pictures of three recordings alike to the pixel, as recorded and with changing probes; 0 validation errors; tests/rsx scenes with it 762 checks, 0 failures.
- In the game (second level, 4K, MSAA 4x, the view turning, one run each): sets made 173 to 0.3 a frame, state and passes 612 to 439 us. The card is the limit there (95 % busy): 1 % low 212 and 211, no difference.
- In the user's own session before it: state and passes some 650 us standing still, 940 to 1,060 moving.
- At the bridge, the place it was made for, with [[card-watch]]: 1 % / 0.1 % low 164.6 / 148.1 to 180.0 / 169.6 ([data](../../docs/data/bridge-2026-12-31.txt)); new sets 0.0 to 0.2 a frame with up to 710 new probes.
- **The Steam Deck, 2027-01-01** ([data](../../docs/data/bridge-main-thread-2027-01-01.txt), 12), one run each at the bridge: state and passes 1.52 to 1.02 ms a frame, textures 1.78 to 1.87, the queue thread 7.89 to 7.32. 206 uploads a frame become 292, and it pays all the same.

## History and pitfalls

- 2027-01-02: in the public release 0.2.0. "This PC only" and "not pushed" below were true on their day.
- 2026-12-31: built (feature/probe-homes, this PC only). First thought was to take the upload off the drawing thread; the log's times showed that the sets cost twice as much as the upload.
- A replay of two frames in turn shows many "new" probes with it on where there are none in the game: the two frames take each other's layers.
- **2026-12-31, 12:06, in the version the user starts** (the user: "Yes, got can put those in the normal version."): `release/btd-0.1` d62aea1 (this PC only, not pushed; package play-release, the exe before it kept as K2XPC.before-probes.exe), without the boxes in pieces. Once at the bridge: 187.7 / 174.5 at the screen (1 % / 0.1 % low), 164.6 / 148.1 before. Not on the Deck.
