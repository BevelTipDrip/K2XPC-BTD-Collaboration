---
id: sounds-in-turns
title: "KZ_SOUND_TURNS: each sound is brought up to date every 33 ms in its turn, not every sound in every frame"
digest: "A sound that begins is updated by 64D0F8, not by the loop: told apart by the return address. Never all in one frame; each gets the time of all frames since."
chapter: often
plain: "For every sound that can be heard the game works out volume, muffling and direction anew in every frame, on the console 30 times a second. At 90 frames that is three times the work for nothing one hears. Now each sound has its turn 30 times a second."
gain: "63 % of the sounds' updates left out; their time on the PC 0.11 → 0.02 ms a frame, on the Deck 0.65 → 0.31 (one pair, to be confirmed); nothing to see in the missed refreshes"
area: runtime
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/sound_turns.cpp
  - runtime/src/ppu_native.cpp
symbols:
  - sound_turns_start
settings:
  - KZ_SOUND_TURNS
tests: []
docs:
  - data/bridge-main-thread-2027-01-01.txt
issues:
  - "[[giant-ticks]]"
  - "[[deck-battle]]"
depends_on: []
related:
  - "[[sound-rays]]"
checked: 2027-01-01
---
## What it does

Once a frame (65A9A8, from the end of the main loop) the engine goes through its sounds: 65A280 says where each is and which can be heard, then the loop in 65A870 brings every audible one up to date: 64CE38 works out how fast it moves and calls the sound's own update (65F158, 65FED0, 661A38: volume, filters, direction). That was 0.96 ms of the main thread in every frame at the bridge on the Deck.

With `KZ_SOUND_TURNS=33` the call of 64CE38 from that loop is left out until 33 ms have passed for this sound; then it gets the time of all frames since (the event's +28 is changed for the call and put back). At 90 frames a second that is every third one, at 237 every eighth, at 30 every one.

## Invariants

- A sound that begins is brought up to date at once: 64D0F8 calls 64CE38 itself, with another return address. After that the loop takes it for a new one, as it does any that was not in the list the frame before.
- The first wait is between an eighth and the whole of the time, by the sound's address, so that those that begin together do not come together for good.
- Positions and which sounds can be heard (65A280) stay in every frame.
- A time of 0 (pause) goes through as it is.

## Interactions

- [[sound-rays]]: the answers of the rays come every 33 ms as well (653988, before the loop); not tied to the turns.
- It replaces a function at the start (`replace_function`): nobody has to build the game code anew.

## Evidence

- Where the time goes: [data](../../docs/data/bridge-main-thread-2027-01-01.txt), 8.
- Measured (data, 9), a clock around the updates: the Deck 0.650 to 0.305 ms a frame (63 % left out), the PC 0.108 to 0.020. Missed refreshes at the bridge: 72, 38, 39 without, 60 and 140 with: more apart than this could change.
- Nobody has listened yet: off until the user has.

## History and pitfalls

- 2027-01-01: proposed from the breakdown of the ordinary frame; the user: "Yes, you can build the sound change and test it."
- The count at the end ("sounds: N updates, M left out") must be hung in when the first one is left out: others set `kz_at_exit` without calling the one before.
