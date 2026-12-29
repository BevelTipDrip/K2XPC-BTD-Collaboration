---
id: vertices-native
title: "KZ_VERTICES_NATIVE: the vertices of particles (wws01) as a whole job in C++"
digest: "Being written."
chapter: native
plain: "The corners of each particle on the screen, worked out where the data lies."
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
  - KZ_VERTICES_NATIVE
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
