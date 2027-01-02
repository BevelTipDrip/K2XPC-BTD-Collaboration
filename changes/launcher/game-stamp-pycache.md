---
id: game-stamp-pycache
title: "The game code's stamp leaves out Python byte code, and the build runs Python with -B: a new package of the same K2XPC no longer asks to build the game again"
digest: "The stamp must hash only inputs of the build, never what the build itself writes under sdk/ or tools/: such a file makes every fresh copy look stale."
chapter: build
plain: "The launcher asked to build the game code again although nothing had changed: files that Python writes were part of the check."
gain: "one needless rebuild less for each new package"
area: launcher
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/155)
files:
  - runtime/src/game_build.cpp
symbols:
  - stamp_of
  - game_build_run
settings: []
tests: []
docs:
  - building-and-tools.md
issues:
  - "[[gpu-half-busy-uneven-frames]]"
depends_on: []
related: []
checked: 2026-12-22
---
## What it does

`game_build_current` compares `game/k2xpc_game.stamp` with `stamp_of`: a SHA-256 of the EBOOT's segments, the game
link version, every file under the install's `sdk/` and `tools/`, and the bundled clang-cl and lld-link. The build
ran its Python tools (`spurecomp.py`, `shaders/prepare.py`) with `-E -s` but not `-B`, so Python wrote `__pycache__`
into `tools/`, and the stamp written at the end of the build included those files. A fresh copy of the same K2XPC has
none, so its stamp differed and the launcher asked to build the game again, for nothing. Now `stamp_of` skips
`__pycache__` folders and `.pyc` files, and both Python calls pass `-B`.

## Invariants

- `stamp_of` hashes inputs of the build only: what the build writes must not land under `sdk/` or `tools/`, or be
  skipped there.
- The stamp formula changed once with this: every existing game build is stale one time.
- `multiprocessing` workers inherit `-B` (spawn passes the interpreter's flags on).

## Interactions

- Upstream's updater installs a new version into the same folder: its tools differ anyway, so a rebuild after an update
  is expected and still happens. What this removes is the rebuild of an unchanged K2XPC, which shows most in
  development (every `build.sh package`), but also for a player whose copy is unpacked again.

## Evidence

- 2026-12-22: the package the game code was built with (21:28) and a new package of the same code (22:31) had
  byte-identical `sdk/` and `tools/` files; the only difference: nine `tools/**/__pycache__/*.cpython-312.pyc` in the
  older one. The launcher asked to build again for the new one (the user: "is there a reason why I have to keep
  rebuilding the game code every time you update something?").
- **Run** 2026-12-22, checked with a replica of `stamp_of` (a scratch script, validated: it gives the stamp the
  launcher wrote at 21:28, `c314af01...`, for the package it was written with). The package of 22:31 gave `8c8a1d58...`
  under the old formula: the mismatch behind the user's rebuilds. With the fix: the game code built once from the
  command line (`--build-game`, exit 0, 70 s), stamp `8c8a1d58...`, no `__pycache__` left in `tools/`; then a fresh
  package (22:46): its stamp, recomputed, is the same `8c8a1d58...`, so the launcher takes the game code as current.
  Not yet seen in the launcher's own window.

## History and pitfalls

- 2026-12-22: found and fixed at the user's request ("do that before I run these").
- 2026-12-24: on plain 1.0.9 the problem is still there (9 .pyc files); branch `to-upstream/game-stamp` ready, not sent ([data](../../docs/data/upstream-first-2026-12-24.txt)).
