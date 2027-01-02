---
id: performance-fixes
kind: issue
title: "The user's additional performance fixes, brought to K2XPC"
state: done
opened: 2026-12-22
updated: 2027-01-02
cards: []
docs: []
---
## Now (2027-01-02): done

This was the way into the performance work, which has had its own items since 2026-12-22; what it brought: [PERFORMANCE.md](../docs/PERFORMANCE.md).
Which "easy wins" the user had in mind that day was never written down here. If one of them is still missing, it gets an item of its own.

## Before (2026-12-22)

From the fork's GitHub description (the user's words): "I have some additional performance fixes". Nothing of them is
in this repo: `main` equals upstream's 1.0.6, and the fork has no other branch.

The user, 2026-12-22: "We still have to do some profiling and testing, but I think I know some easy wins for
performance." So: profile first (a baseline on this PC with `sands.py`, then the capture skills), then the user's
easy wins, each proposed, measured and carded.

First candidate (2026-12-22): [gpu-half-busy-uneven-frames](gpu-half-busy-uneven-frames.md), uneven frames with the
GPU about half busy.

Before measuring: [build-setup](build-setup.md); then the skills build-ab (A/B with `sands.py`) and
frame-jitter-capture. Upstream's own performance work and numbers are in its STATUS.md (Corinth Sands, 1440p, no limit).

## Ruled out

None yet.

## Evidence

- `git branch -a` (2026-12-22): `main`, `origin/main`, `upstream/main`, all at `f6c7467`.

## Timeline

- 2026-12-22: opened from the fork's description.
- 2026-12-22: the user: profiling and testing first; easy wins in mind.
- 2027-01-02: closed, in a review of all notes.
