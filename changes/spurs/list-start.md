---
id: list-start
title: "The draw lists (elf06, elf07, elf08) start without their whole program in the local store"
digest: "A file that declares an image range was ignored if it was linked before native.cpp: the list of native jobs has to be constinit."
chapter: often
plain: "Three programs of ours still had the old program copied into place before they began, though they need only its tables."
gain: "not measured; estimate: some 0.45 ms a frame on the Steam Deck"
area: spurs
status: active
default: on
origin: ours
upstream: no
files:
  - runtime/src/native.cpp
  - runtime/src/forward.cpp
  - runtime/src/geometry.cpp
  - runtime/src/shadows.cpp
  - runtime/src/lists.h
  - runtime/src/spurs.cpp
symbols:
  - wholes
settings: []
tests: []
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[deck-battle]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[geometry-native]]"
  - "[[forward-native]]"
  - "[[shadows-native]]"
  - "[[visibility-native]]"
checked: 2027-01-02
---
## What it does

Before a task runs, its ELF is copied into the local store: 21, 34 and 37 us for elf06, 08, 07 on the Steam Deck, and 3.5 MB a frame written. [[visibility-native]] had declared which part it needs; now these three do as well: only their tables, 150 to 900 bytes.

## Invariants

- What lies outside a declared range is not there. The player of the tapes overwrites it, so a range that is too short shows at once (0 of 40).

## Interactions

- No switch of its own: it is at work whenever the native lists are ([[forward-native]], [[geometry-native]], [[shadows-native]]; also [[lights-list-native]] and [[schedule-native]]).
- The list of native jobs is `constinit` since: made at run time, it had lost the ranges of files linked before it, without a word.

## Evidence

- Tape tasks: 40 of 40 for each, translated and natively. Not measured on the Deck yet.

## History and pitfalls

- 2026-12-31: written by a sub-agent from the translated program (the user: "Let's utilize sub-agents to re-write the remaining SPU functions we found to still be expensive on the steam deck."). In `setup/skin-and-sound-2026-12-31`, on by default there; the PC's test version.
- elf07's table for dithering is in its range, but no tape reads it.
