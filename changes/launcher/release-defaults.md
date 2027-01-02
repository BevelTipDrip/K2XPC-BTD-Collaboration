---
id: release-defaults
title: "K2XPC_BTD: our changes on by themselves in a release, with a name, version and update address of their own"
digest: "A new switch for players goes into the table in defaults.cpp. KZ_DEFAULTS=0 is not K2XPC without ours: what is on in the source (post-at-once ..) stays."
chapter: build
plain: "Everything measured so far is off unless a switch is set. In the version for others it is on by itself."
gain: "nothing by itself: it carries the others to people who set no switches"
area: launcher
status: active
default: on
origin: ours
upstream: no
files:
  - runtime/src/defaults.cpp
  - runtime/src/updater.cpp
  - runtime/res/k2xpc.rc
  - runtime/include/kz/player.h
  - CMakeLists.txt
  - linux/ninja.py
  - tools/package/make_package.sh
symbols: []
settings:
  - KZ_DEFAULTS
tests: []
docs:
  - setup-all-native.md
issues:
  - "[[first-release]]"
depends_on: []
related:
  - "[[player-build]]"
checked: 2027-01-02
---
## What it does

Made on `release/btd-0.1`; every build of our line has it. Each change has a switch, an environment variable, that is asked for once, often before main() runs. The table in `defaults.cpp` is put into the environment before that
(`init_seg(lib)` on Windows, `init_priority(101)` on Linux). What is given from outside stays: `KZ_HZB=0` switches that one off, `KZ_DEFAULTS=0` leaves the whole table out.

Only in packages (`K2XPC_PACKAGE`; on Linux unless `KZ_DEV` is set for ninja.py), so tests and development builds are as before. Also there: the players' build, `/PDBALTPATH` and `__FILE_NAME__` (no paths of the PC it was built on),
the launcher's name, a version of its own (`runtime/res/k2xpc.rc`), updates from our releases with a tag `btd-<version>` (test versions count), `~/K2XPC-BTD` on Linux, STEADY GRAPHICS CLOCK off.

## Invariants

- A switch is in the table with the value we play with, and its `0` has to switch it off. **Except `KZ_PIECE`: off is 100.** With 0 every draw sends a batch of its own (`draws.size() >= piece` in state.cpp).
- **`KZ_DEFAULTS=0` is no baseline.** It only leaves the table out. What is on in the source stays on, among it [[post-at-once]], [[small-textures]], [[textures-stay]], [[sets-spread]], [[program-table]], [[newest-count]],
  [[script-refs]], [[loads-used]], [[main-waits]] and [[log-memory]]. post-at-once then runs without [[present-thread]], which its card warns of. To compare with K2XPC without ours take upstream's own package.
- The zip's folder is `K2XPC-BTD/`, its name `K2XPC-BTD-<version>.zip`; the AppImage `K2XPC-BTD-x86_64.AppImage`: the launcher's update takes no other.
- Not in the table: `KZ_STAGES_CORE` (for one processor), everything that only measures. `KZ_FRAMES_AHEAD` stands in it for Windows only, as `auto` ([[frames-ahead]]).

## Interactions

- [[player-build]]: a switch of its list cannot be set from outside in a release.

## Evidence

- 2026-12-29, 4affcf8, the package for Windows: 179 MB; no path or name of the PC it was built on in any of its files (searched), nothing of the game in it.

- The first start as a new player, in an empty folder, through the launcher (its own test aids: `KZ_LAUNCHER_SHOTS`, `KZ_LAUNCHER_KEYS`): game found, game code built with the package's own compiler in about a minute, "Shaders ready".
- In the game, no switch set (db5b7cb, second level, one run each, no error): the monitor's refreshes, 1 % / 0.1 % low: UNCAPPED behind RTSS at 237: 227 to 229 / 217 to 224; 120: 112 to 114 / 111 to 113; 60 (each picture twice): 113 to 116 / 111 to 115.
  With `KZ_DEFAULTS=0` at 60: 53 / 52, every second gap uneven (taken then for K2XPC without ours, which it is not: Invariants). Pictures alike but for the smoke's drift (six a view, each way).
- Steam Deck, the AppImage in an empty folder: built in 6 min 26 s, then 60 fps with 1 of 568 frames late in the canisters' explosion and none of 720 while shooting.
- [Data](../../docs/data/release-0.1.0-2026-12-29.txt).

## History and pitfalls

- 2027-01-02: corrected: this card had said since 29 December that `KZ_DEFAULTS=0` leaves none of ours, and that `KZ_FRAMES_AHEAD` is not in the table. The comment at the head of defaults.cpp and the log line "none of the changes is on by itself" still say the first.
- UNCAPPED was wrong at first (4affcf8): one frame ahead there makes the game's own steps 3 and 9 ms long though the screen is even. Now [[frames-ahead]] `auto`.
- The AppImage held Python's `__pycache__` from runs here, with folder names of this PC's Linux in them: build.sh leaves them out. Search every package for paths before it goes out.
- A run in which pictures were taken had one view at 60 with 81 % even refreshes; without pictures twice 99 to 100 %.

- 2026-12-29: written.
