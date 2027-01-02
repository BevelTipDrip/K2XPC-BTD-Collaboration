---
id: upstream-features
title: "From upstream 1.1.7 to 1.2.1: input, accessibility, character detail, ranks, launcher"
digest: "What is drawn from the mouse asks hand_shown(), what the engine gets asks hand(): new code from upstream reads hand() everywhere. Without its frame pacing."
chapter: port
plain: "Features of the original project, taken over into ours: the mouse in vehicles and at mounted guns, aiming that goes with the zoom, no head bob, vibration strength, finer soldiers, ranks in Skirmish."
gain: "features, not speed"
area: runtime
status: active
default: on
origin: upstream
upstream: no
files:
  - runtime/src/kbm.cpp
  - runtime/src/input.cpp
  - runtime/src/stick_use.h
  - runtime/src/head_bob.cpp
  - runtime/src/soldier_detail.cpp
  - runtime/src/entity_links.cpp
  - runtime/src/skirmish.cpp
  - runtime/src/port_menu.cpp
  - runtime/src/port_settings.cpp
  - runtime/src/launcher.cpp
  - runtime/src/launcher_data.inc
symbols:
  - ride_drawn
  - tank_view
  - exo_drawn
  - zoom_factor
  - make_shortcut
settings: []
tests:
  - tests/pad
  - tests/settings
docs:
  - data/new-options-2026-12-31.txt
  - upstream-features-2026-12-31.md
issues:
  - "[[upstream-contributions]]"
depends_on: []
related:
  - "[[mouse-cut]]"
  - "[[frames-ahead]]"
checked: 2026-12-31
---
## What it does

The user, 2026-12-31, on the list of [upstream's features](../../docs/upstream-features-2026-12-31.md): the mouse in vehicles "seems worth doing", the zoom "it's worth checking if his implementation is correct, and then pulling it in", HEAD BOB, VIBRATION STRENGTH, CHARACTER DETAIL ("investigating how he does it (we don't want to break culling)"), ranks, shortcut and folder: yes. The package without Python: "I'm fine skipping it".

- Merged by lines, and word by word inside the conflicts, from v1.1.6 to v1.2.1 (feature/upstream-1.2.1, ace96be; in release 0.2.0). Not taken: its frame pacing, 4096 SOFT, the tidying of Python files, the package without Python.
- **The zoom is right**: turning times tan(half the angle seen) / tan(half the angle from the hip), the angle being the one that is drawn; so the same way of the hand is the same way on the screen at any zoom. AIM SENSITIVITY comes on top and starts anew at 100 once.
- **CHARACTER DETAIL does not touch culling**: it scales the distance by which a soldier's parts choose their model (sub_004654A0).
- `K2XPC Skip Launcher.exe` is gone from the package; the shortcut is called "Killzone 2 (K2XPC BTD)", as an official one may stand beside it.

## Invariants

- Three places that draw read `hand_shown()`: `ride_drawn`, `tank_view`, `exo_drawn`. `aim_exo` tells the engine where to shoot: `hand()`.
- Only what the menu needs of upstream's rows; its row 4097 of SHADOW QUALITY is not offered.

## Interactions

- CHARACTER DETAIL takes more of the 90 shared blocks of 256 KB; upstream's guard looks at one frame alone. With [[frames-ahead]] 2 there are more frames under way: not tried yet.

## Evidence

- Suites: pad with upstream's new tests of the stick (707 checks), mouse, settings (77), renderer in nine variants: 0 wrong. Builds on Windows and Linux.
- In the game (PC, VRR 237, 4K, MSAA 4x, FRAMES AHEAD 2, second level, one run each): uf-1 as it comes, uf-2 with CHARACTER DETAIL 300 and HEAD BOB off: no error, the pictures alike. Few soldiers are in that place, so it says little about CHARACTER DETAIL.
- No loss of speed: with the settings of the evening before 320.2 / 325.9 fps standing / turning against 317.3 / 325.4, 0.1 % lows 227.5 / 194.1 against 215.4 / 186.4 (data/new-options-2026-12-31.txt). CHARACTER DETAIL 300: standing 291.0 against 300.3 fps, 0.1 % 204.1 against 215.0.
- **Not tried:** tank, exoskeleton, mounted guns, the zoom by hand, a controller, Skirmish with ranks, the shortcut, CHARACTER DETAIL 300 in the middle of a battle. On the Deck since 2026-12-31: runs, no warning; CHARACTER DETAIL 300 at the checkpoint before the tanks changes nothing measurable.

## History and pitfalls

- 2026-12-31: a merge word by word of the whole of kbm.cpp lost its place and gave 221 conflicts; inside of the four conflicts by lines it left one.
