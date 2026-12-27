---
id: main-waits
title: "Mouse aiming remembers which memory of the game is there, and asks Windows only once a page"
digest: "mem_mapped() trusts a page until given_back rises: every way that frees or unmaps guest memory has to raise it, after the fact."
chapter: port
plain: "The mouse code asked Windows for every address whether it is valid. Now it remembers."
gain: "about 0.45 ms of each logic tick"
area: runtime
status: active
default: on
origin: ours
upstream: submitted https://github.com/dodoflump/K2XPC/pull/133
files:
  - runtime/src/runtime.cpp
  - runtime/src/runtime.h
  - runtime/src/kbm.cpp
  - runtime/src/spurs.cpp
symbols:
  - mem_mapped
  - mapped
  - given_back
settings: []
tests: []
docs: []
issues:
  - "[[main-thread-waits]]"
depends_on: []
related:
  - "[[task-footprint]]"
checked: 2026-12-23
---
## What it does

The port's mouse and keyboard code checks addresses it finds in the game's objects before it reads them (`mapped()` in kbm.cpp). It asked Windows by VirtualQuery each time: 0.45 ms of every game
tick on the main thread (samples, [data](../../docs/data/main-thread-2026-12-23.txt)). `mem_mapped()` (runtime.cpp) keeps, per thread, 256 pages that were there, and asks only for others.

The same commit lets `KZ_WAITS_TOUCH` name programs that run as jobs (wws00 to wws27), not only tasks ([[task-footprint]]).

## Invariants

- `given_back` goes up after memory is given back (`mem_free`, `section_unmap`), never before: a page asked about in between must not count for the new number.
- Only "it is there" is kept, never "it is not".

## Interactions

- Pages the write watch has made inaccessible: a first question says no, as before; a remembered page says yes, and the read then goes through the watch as any read of the game's.

## Evidence

- **Run 2026-12-23** by `tools/k2xauto.py`, one run each, light view, before the limiter: 1 % / 0.1 % low 178 / 160 fps against 167 / 150, frame to frame p99 1.80 against 2.28 ms; the first frame of a tick 4.21 ms (p50)
  against 5.19, frames more than 1 ms over the middle 0.36 a tick against 0.52. **Not surely all of it is this change:** that build also had the hook of [[particles-late]], off, which waits for the particle update in a tighter loop.
- The light view differs from run to run by 10 % over 12 seconds, so these numbers are weak; what the samples said, 0.45 ms a tick, is not.
- SPURS suite 2026-12-23, 21:25: 0 failed.

## History and pitfalls

- 2026-12-23: built, run, merged into `work`.
- **2026-12-24, what it is worth depends on the rest** ([data](../../docs/data/series-2026-12-24.txt)): alone on plain 1.0.9 no gain shows; at the end of the series for upstream it takes the 1 % low in the smoky view from 147 to 175 fps
  and long frames from some 10 to 2 a second.
- **2026-12-24, on upstream 1.1.0 there is a second way to give memory back:** `section_unmap` has a version of its own for Linux in `runtime.cpp`. The first port compiled the counter for Windows only (the Linux build would have failed) and did not
  raise it there (a page that is gone would have counted as there). Both put right in branch `v110/9-address-check`; to be taken over when `work` goes to 1.1.0.
