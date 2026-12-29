---
id: first-release
kind: issue
title: "A release of our own for people to test, Windows and Linux"
state: in progress
priority: high
opened: 2026-12-29
updated: 2026-12-29
cards: []
issues:
  - "[[upstream-contributions]]"
  - "[[deck-pacing]]"
  - "[[input-latency]]"
docs:
  - setup-all-native.md
  - licence-statement.md
---
## Now (2026-12-29)

**The user:** "I'd like to build windows/Linux versions and post a release on our repo for people to test." Nothing is published without a go for the finished text and files.

## Before anything goes out

1. **Our switches have to be on by themselves.** They are off unless set, and players set none: a table of our defaults at the start of the program; KZ_X=0 still turns one off.
2. **The launcher looks for updates in upstream's releases** (`update_check`, launcher.cpp) and would put upstream's next version in the place of ours. To point at our releases, or off.
3. **The exe holds paths of the PC it was built on** (the pdb's place, `__FILE__`): built with the paths mapped away, and searched before it goes out.
4. The players' build ([[player-build]]): without recorders and switches that only measure.
5. A name and a version of its own in the launcher, the log and the window, so that a report tells whose build it is. README: what it is, credit to K2XPC and its author, what to report and where; nothing of the game in it.
6. Windows: `tools/package/make_package.sh`. Linux: `kb/tools/linux/deck/build.sh` puts our program into upstream's AppImage: look at what of it is upstream's.
7. Tried as a new player does: an empty folder, the launcher finds the game, builds the game code, a level; on this PC and on the Deck.
8. Release notes with what was measured, on what, and what is not tried (AMD and Intel cards on Windows, slower processors).

## Ruled out

## Evidence

- `strings` over package play-native: the user's folder in the pdb path and in five source paths.

## Timeline

- 2026-12-29: opened.
