---
id: task-footprint
title: "KZ_WAITS_TOUCH: every transfer of the engine's draw-list tasks, to see which of them need each other's data"
digest: "Frames with number & 127 below 4 are slower while it is on: leave them out of timings. It sees SPU transfers only, nothing the PPU or the card touches."
chapter: measure
plain: "Records which memory each step of the frame reads and writes, to prove that two steps may run side by side."
gain: "the proof behind lights-early"
area: tooling
status: diagnostic
default: off
origin: ours
upstream: no
files:
  - runtime/src/audit.h
  - runtime/src/gpu/audit.cpp
  - runtime/src/spu.cpp
  - runtime/src/spu.h
  - runtime/src/spurs.cpp
symbols:
  - touched
  - touch_begin
  - TouchRun
settings:
  - KZ_WAITS_TOUCH
tests: []
docs: []
issues:
  - "[[gpu-half-busy-uneven-frames]]"
depends_on:
  - "[[wait-audit]]"
related:
  - "[[ray-split]]"
checked: 2026-12-23
---
## What it does

With `KZ_WAITS=<file>` and `KZ_WAITS_TOUCH=1` (the tasks elf06, elf07, elf08, elf09, elf11, elf13; or a list of program names with
commas), in 4 of every 128 frames: an event TOUCH per transfer (address, size, read or written, the run's number) and TOUCH_RUN per
run. An SPU program reaches main memory by transfers only, so this is everything these tasks can share. Read with
`kb/tools/k2xtouch.py`: per pair of tasks what the later one reads that the earlier wrote, and the lines several of them change by
conditional stores.

## Invariants

- `TouchRun` takes `SpuContext::mem` away for the run: with it, `spu_transfer` (`runtime/include/kz/spu_context.h`) makes every plain transfer
  (32 bytes to 16 KB, whole quadwords) itself, and nothing in `spu.cpp` sees it. **A hook in `transfer` alone misses most of what a program does.**
- A run that begins in a recorded frame is recorded to its end (`SpuThread::touch`), also when the frames move on.
- `SpuThread::touch` is 0 outside of `TouchRun`: a worker's local store is used by many programs.
- A line read again and again unchanged (a program that polls) is recorded once.
- Kinds are known to the readers by number: TOUCH 35, TOUCH_RUN 36.

## Interactions

- wait-audit: same file, same events, same limit of 33 million.
- Off, a transfer costs one test of a field of its thread.

## Evidence

- The reader on a made-up file with planted meetings (64 bytes that one task reads of another's, a store into what another reads, a
  shared line, a chain cut off): all found, nothing else.
- Suites pad, text and renderer: 0 failed. SPURS suite (the user's go, 2026-12-23), off, and recording elf05 while it inflates: 6.8 to 7.7
  million checks, 0 failed. It recorded 43,230 runs and 609,238 transfers, each inside its run; 52.4 MB written, and the suite inflates
  52.3 MB. The first try had shown 0 bytes read: that is how the fast path was found.
- **Run by the user 2026-12-23 17:37**: 633 whole chains ([data](../../docs/data/touch-2026-12-23.txt)). With the jobs and hashes of KZ_WAITS on as well, the
  33.5 million events were full after some 2.5 minutes: turn those off for longer runs (`KZ_WAITS_JOBS=0,KZ_WAITS_HASH=0`).

## History and pitfalls

- 2026-12-23: built on branch `feature/task-footprint`, from `feature/vertex-keep`.
- Bytes that are read are not all used: a transfer often takes more than it needs. Few shared bytes: look at them (`--pages`).
- What the main thread reads of these tasks' results is not in it.
