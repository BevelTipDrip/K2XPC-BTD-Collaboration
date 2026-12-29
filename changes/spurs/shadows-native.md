---
id: shadows-native
title: "KZ_SHADOWS_NATIVE: the draw lists of the shadow maps (elf06) as a whole in C++"
digest: "Being written. Shares its writer of commands with geometry-native; parts as in shadow-parts."
chapter: native
plain: "The lists of what casts shadows, made on the game's memory instead of copies."
gain: "being written"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/native.h
symbols: []
settings:
  - KZ_SHADOWS_NATIVE
tests: []
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[job-tapes]]"
checked: 2026-12-28
---
## What it does

A sub-agent is at it (2026-12-28).

## Invariants

- The same results as the program, to the last bit, wherever anybody reads them.

## Interactions

None known yet.

## Evidence

None yet.

## History and pitfalls

- 2026-12-28: begun.
