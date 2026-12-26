---
id: log-memory
title: "The log, KZ_FRAMES and a KZ_TIMELINE stay in memory while the game runs and are written when it ends"
digest: "Every way out of the process must call fflush, or the log is lost. Default only for our own log file; a given stderr is written at once as before."
chapter: port
plain: "Each log line was written to the disk while the game waited. Now lines stay in memory until the game ends."
gain: "242 us a line → 0.4"
area: runtime
status: active
default: on
origin: ours
upstream: candidate
files:
  - runtime/src/runtime.cpp
  - runtime/src/runtime.h
  - runtime/src/main.cpp
  - runtime/src/gcm.cpp
  - runtime/src/imports.cpp
  - runtime/src/spu.cpp
  - runtime/src/gpu/state.cpp
symbols:
  - log_keep
  - kz_log_kept
  - kz_log
settings:
  - KZ_LOG_MEMORY
tests:
  - rsx_tests scenes
docs: []
issues:
  - "[[gpu-half-busy-uneven-frames]]"
depends_on: []
related:
  - "[[wait-audit]]"
  - "[[frame-transfers]]"
checked: 2026-12-22
---
## What it does

`log_keep` gives stderr and stdout large buffers (8 MB, 1 MB) and `kz_log` stops flushing. The user, 2026-12-22: "If we
are writing directly to the hard drive when we're logging, that that in and of itself will affect our measurements
significantly. In medieval we implemented a buffer that held all the logs in memory, and then wrote them when the game
was closed." On by default when the log is K2XPC.exe's own file; off when stderr was given (upstream's `tools\\bench`
drivers read the log while the game runs). `KZ_LOG_MEMORY=0` / `1` decides otherwise.

## Invariants

- Every way out calls `fflush` before `TerminateProcess`; an unhandled exception does through a filter that `log_keep` sets.
- A thread writes the log twice a second while `gcm_flips` stands still (start, loading, a hang), never while frames come.
- Lost only when the process is killed from outside while frames still come: the lines since they began.
- stdout (the game's own prints) has its own buffer: its lines may stand elsewhere in the file than their time.

## Interactions

- KZ_TIMELINE is then printed at the end, through `kz_at_exit`; before, printing 300 frames slowed the next 12 s.
- hang-crash-capture: the log of a hung game is complete half a second after its last frame.
- Still written while playing: the list of pipelines (`pipeline.cpp`, `key_file`), once for each new pipeline.

## Evidence

- Measured 2026-12-22 on this PC with a small program: a line 242 us before, 0.37 us now; KZ_FRAMES 3.7 us a flip, at
  worst 441 us, before. The game logs about 1.5 lines a second in the level (four at once every 600 frames), so this
  removes a stall of about 1 ms every few seconds, not the swings from frame to frame.
- `log_keep` in that program: quit, hang (killed after 3 s without frames) and crash leave the log; 0 bytes written
  during 300 frames.

## History and pitfalls

- 2026-12-22: MediEvil found the same (`stdio-one-write-per-line`: 60-70 us a line, unbuffered).
- 2026-12-22 23:22, **run** by the user: the log whole after a normal quit; the swings as before.
