---
id: player-build
title: "KZ_PLAYER (CMake): a build without the recorder, the timing of every draw and the switches that only log, measure or check"
digest: "A test switch: #ifndef KZ_PLAYER where it is read. Not into the list in player.h: that file counts for the game code's stamp, so all players would rebuild."
chapter: measure
plain: "A build for players in which the tools for development do not exist at all, not even switched off."
gain: "1 to 3 % less time per draw in a replay, about 0.1 ms in a heavy frame; no difference in the game"
area: tooling
status: diagnostic
default: on
origin: ours
upstream: candidate
files:
  - CMakeLists.txt
  - runtime/include/kz/player.h
  - runtime/src/audit.h
  - runtime/src/gpu/audit.cpp
  - runtime/src/gpu/state.cpp
  - tools/rsxreplay.cpp
symbols: []
settings: []
tests:
  - rsx_tests
docs:
  - data/native-physics-and-player-build-2026-12-26.txt
issues: []
depends_on: []
related:
  - "[[wait-audit]]"
  - "[[log-memory]]"
  - "[[f9-recorder]]"
checked: 2027-01-02
---
## What it does

The user, 2026-12-26: "Out own logging/recording may be contributing to some of the remaining slowdowns, also logging/recording/unused logic the upstream dev has in." and "Medievil had a player oriented one and a dev build".

`-DKZ_PLAYER=ON` puts `kz/player.h` in front of every source file of the exe and the renderer. It makes `getenv` of some 50 named switches a constant "not set", which the compiler sees, so the code behind them goes. `audit.h` has an
empty recorder, `state.cpp` no timer (nine readings of the processor's clock in every draw, for one line in the log).

## Invariants

- The list holds only what logs, records, measures or checks. A switch that changes what the game does, or that a player may be asked to set (`KZ_BUGS`, `KZ_FRAMES`, `KZ_LOG_TIME`), stays out of it.
- **player.h stays byte for byte as in the last release** (2027-01-02). It lies in the package's `sdk/`, and the stamp of the game code covers that whole folder: two names added to the list would have made everybody who updates build
  the game again, 6.5 minutes on the Deck. A new test switch goes into `#ifndef KZ_PLAYER` where it is read (minds.cpp). Names can be added when the game code is built anew anyway. `tools/release_check.py OLD.zip NEW.zip` tells.
- `getenv` is a macro there: called by its name with a literal, never as `std::getenv`.
- What such a build cannot do: F8 and `KZ_WAITS`, `KZ_TRANSFERS`, the samplers, `KZ_NATIVE_CHECK`. Its log says 0.00 us per draw.

## Interactions

- On in the packages (`make_package.sh`, `linux/ninja.py`). The builds with the recorder (`play-*` on the PC, `KZ_DEV` on Linux) are made without it.
- [[log-memory]]: the log itself costs players nothing, it is kept in memory already.
- [[f9-recorder]] stays in: F9 is for players.

## Evidence

[Data](../../docs/data/native-physics-and-player-build-2026-12-26.txt), C to E.

- **The replay of a heavy view:** 1 to 3 % less time per draw, about 0.1 ms in a frame of 2,000 to 2,700 draws.
- **In the game** (six cores, second level, one run each): 162 and 160 fps 1 % low standing, 169 and 169 swinging, 216 and 214 shooting: no difference.
- So what is left of our tools and upstream's is small. The two that did cost were found before: [[wait-audit]]'s counters (12 % of a draw, 2026-12-25) and [[f9-recorder]] (0.76 ms a frame).
- In `work` (24fb2da), off; the play build is made without it, since F8 and the recorder are wanted there. The renderer suite passes on the branch with the option off, all nine variants. With it on: three runs of the game, no fault.

## History and pitfalls

- 2026-12-26: a lead that was none: the counts for profile-guided optimisation are upstream's and do not fit our code (E). In a replay they cost 5 %, in the game nothing that could be measured, and counts of our own gained nothing.
- 2026-12-28, on the Steam Deck (the user: "would be more likely to impact performance on the deck than anywhere else"): no difference in two views at 60 fps, 54.2 against 54.0 and 56.2 against 56.6 fps ([data](../../docs/data/deck-presenting-2026-12-28.txt)).
