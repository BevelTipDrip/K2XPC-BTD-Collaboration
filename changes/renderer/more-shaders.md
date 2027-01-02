---
id: more-shaders
title: "A longer list of shaders that the launcher prepares: with those we met while playing"
digest: "Our list lies in the package's shaders/, never in sdk/ or tools/: those count for the game code's stamp. gpu/list.txt holds the size of the one prepared."
chapter: waits
plain: "The first time something is drawn whose shader is not on the prepared list, the game stands still until it is made. 64 that were missing are on the list now."
gain: "stress route, fresh cache: 3 shaders made while playing in place of 16; in the user's own session such waits were 243 ms, the longest frame 168"
area: renderer
status: active
default: off
origin: ours
upstream: no
files:
  - runtime/src/game_build.cpp
  - tools/package/make_package.sh
  - linux/tree.sh
symbols:
  - shader_list
  - list_current
settings: []
tests: []
docs:
  - data/stress-route-2027-01-02.txt
issues:
  - "[[first-time-shaders]]"
depends_on: []
related:
  - "[[game-stamp-pycache]]"
  - "[[player-build]]"
checked: 2027-01-02
---
## What it does

Branch `feature/more-shaders` (local). The launcher prepares the pipelines of a list, `runtime/game/shaders/pipelines.k2x`: upstream's, 4,917 entries, from what they had played by 1.0.5. Each becomes two or more (MSAA, soft edges: 9,105 with the user's settings).
What is not on it is made when it is first drawn, and the recording thread waits (`pipeline_wait`).

`runtime/game/shaders/pipelines-btd.k2x` is that list and 64 more: 23 from the user's sessions on the PC, 41 from the Deck. Made with `kb/tools/k2xshaderlist.py`. Programs are named by checksum, nothing of the game is in it.
In the package it is `shaders/pipelines.k2x`; if it is there, `game_build.cpp` prepares it in place of upstream's. `gpu/list.txt` keeps the size of the list prepared last: with a longer one the launcher says "The shaders are to be prepared again", once.

## Invariants

- **Not in `sdk/` or `tools/`**: the stamp of the game code covers both ([[player-build]]), and everybody would have to build the game again.
- Lists only grow: the size tells them apart.
- A new entry has program numbers that no session gives (from 0x40000000): `prepare.py` takes an entry for known when the whole key, numbers included, is in the player's file already.

## Interactions

- `tools/shaders/pipeline_list.py --add` (upstream's) compares those numbers, too, so the same pipeline of another session counts as new: not used.

## Evidence

[Data](../../docs/data/stress-route-2027-01-02.txt), 2 and 8. PC, one run each on a cache that had never seen the place: 16 made while playing and 3 waits with upstream's list, 3 made and 1 wait (1.1 ms) with ours; longest frame 14.4 and 7.0 ms.
The update from an installed 0.3.0 tried: the launcher asks once, the game code stays. Not tried on the Deck.

## History and pitfalls

- 2027-01-02: made after the user's stress route ("there was a few isolated high amplitute spikes, which I imagine are a seperate problem").
