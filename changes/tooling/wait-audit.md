---
id: wait-audit
title: "KZ_WAITS: every wait and transfer as an event with cause, thread, beginning and end, the card's on the CPU's clock"
digest: "In memory, written at exit through kz_at_exit. A new transfer or wait needs its own audit:: call; the names passed must be literals."
chapter: measure
plain: "Records every wait, every SPU job and every transfer, with its cause and its thread. Most of what is on this page was found with it."
gain: "-"
area: tooling
status: diagnostic
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/audit.h
  - runtime/src/gpu/audit.cpp
  - runtime/src/gpu/vk.cpp
  - runtime/src/gpu/state.cpp
  - runtime/src/gpu/surface.cpp
  - runtime/src/gpu/watch.cpp
  - runtime/src/gcm.cpp
  - runtime/src/runtime.cpp
  - runtime/src/spu.cpp
  - runtime/src/spurs.cpp
symbols:
  - audit_times
  - batch_wait
  - batch_submit
  - flush_record
  - label_look
  - mirror_no
  - count_now
  - JobSpan
settings:
  - KZ_WAITS
  - KZ_WAITS_HASH
  - KZ_WAITS_JOBS
  - KZ_WAITS_LAST
tests:
  - rsx_tests scenes
docs: []
issues:
  - "[[gpu-half-busy-uneven-frames]]"
depends_on: []
related:
  - "[[frame-transfers]]"
  - "[[log-memory]]"
  - "[[early-block-labels]]"
checked: 2026-12-22
---
## What it does

`KZ_WAITS=<file>`: events of 48 bytes in memory (3 MB at a time, at most 33 million), written when the process ends,
read with `kb/tools/k2xwaits.py`. The user, 2026-12-22: "the readback stats up-stream put in were missing a lot of data,
we want to be thorough, because those transfers, even if smaller, can stall out the whole render pipeline."
New against the log's counters and KZ_TRANSFERS: pixel counts coming back (each a download, 16 bytes; labels queue
behind them), labels held / at once / early, game threads stopped on a page the card owns, why each surface is copied
back and who waited for the card (the calling function), the queue waiting for jobs, labels, the post effects or
commands, SPU programs polling labels or asleep on a line, the main thread's waits by return address, swapchain, submit
and present calls, barriers by kind, blits, post effect inputs and parameters, why the mirror refused vertex data, and
when the card started and ended each batch. `KZ_WAITS_HASH=1` hashes
vertex and index data in 128 of every 1024 frames (what is sent again unchanged, by address); `KZ_WAITS_JOBS=1` records
single SPU jobs, ready counts, bells and workers in 256 others. Read both with `kb/tools/k2xjobs.py`.

## Invariants

- `jobs_now` and `hash_now` never overlap and change only in `audit::flip`; a span that began while on is ended also when off.

- Off, each place costs one test of `audit::on`. On, `VK_EXT_calibrated_timestamps` is enabled and `audit_times` compares
  the clocks every 32 batches; not together with KZ_GPU_PASSES (`marks_on`), which owns the time stamps.
- `audit::flip` puts itself in front of `kz_at_exit` and calls the one before (KZ_TRANSFERS must set its own first).
- Names given to `put` must live as long as the program (`__builtin_FUNCTION()`, literals).
- The third time stamp ends a batch's copies; the card may still run an earlier batch then: take the union of batches.
- Counters: `mirror_no` is set by `mirror` each time it returns false.

## Interactions

- frame-transfers: amounts per frame, kept beside it. Drains inside a batch are counted as barriers, not timed: Nsight
  shows those (`k2xnsys.py`, "GR busy, SMs idle").
- SPU_RUN is wall time in jobs, waits included.

## Evidence

- Built 2026-12-22 on `feature/wait-audit`. rsx_tests scenes 292 checks, 0 failures, 0 validation errors, off and on
  (also hashing). 228 batches: none starts before its submit began or ends after the queue noticed it; submit to start
  p50 7 us, end to noticed p50 57 us. Services and spurs suites not run (they need the user's go).

- 2026-12-22, jobs: rsx_tests 292 checks, 0 failures; `k2xjobs.py` gives the known answers of an invented run. SPURS suite built, not run.
- 2026-12-22 23:45, **run** by the user with jobs and hashes: 16.6 million events (795 MB) in 133 s; p50 / p99 with jobs
  recorded 7.23 / 12.65 ms, hashing 7.58 / 13.25, neither 7.28 / 12.29.

## History and pitfalls

- 2026-12-26: **F8 with `KZ_WAITS_LAST`** (cba1dec; the user's idea): the minute before the key and five seconds after it go into NAME-f8-1.waits while the game runs, from where they lie in memory; the event MARK (42) says when. Tried outside the game (going round, two presses, quitting at once: no gap, the
  same events as in the whole file) and in it: 188 MB in 0.6 s, longest frame meanwhile 6.0 ms. `K2X_F8=1` lets k2xauto.py press it.

- 2026-12-26: `KZ_WAITS_LAST=MB` (87ae2a9): only the last events are kept, round and round, oldest first in the file. 60 MB are 18 s of the second level, 900 MB some four and a half minutes. For play: `k2xplay.py` sets it and keeps the last three files ([[drop-in-long-play]]).

- **2026-12-26: with the jobs recorded (`KZ_WAITS_JOBS=1`, `k2xauto.py --jobs`) the recorder makes stalls of its own**: the drawing and the recording thread stand still together for 1 to 4 ms, about twice a second, 1 % low 178 instead of 200 to
  204 fps ([data](../../docs/data/drawing-thread-2026-12-26.txt), B). Why is not known. Use it to see what runs when, never for lows, and check a long frame's cause in a run without it.

- 2026-12-22: written at the user's request, after the A/B of the data-path experiments.
- 2026-12-22 23:22, **run** by the user: 3,209,779 events (154 MB) in 86 s, written at the normal quit; frame times as in
  the runs without it (p99 11.42, p99.9 13.02 ms).
- **2026-12-24, it cost the renderer 12 % of its draws:** every draw counted several times, each two locked additions to counters that lie beside those of the SPU workers. All runs before commit d137282 have it, the user's with
  profile-session.ps1 too: about 0.4 ms a frame of the renderer's thread in the smoky view. Now that thread has counters of its own: 1.74 us a draw, 1.76 without any recording, 1.98 before
  ([data](../../docs/data/queue-stages-2026-12-24.txt)). The user, same day: "On MediEvil, a lot of switches that were "off" still added overhead, sometimes a lot."
- **2026-12-24, a wait it did not see:** the main thread waits by sleeping 1 us again and again, and only waits over 15 us were recorded; 0.9 ms a frame for the decals ([[decals-first]]) was missing since the beginning, and counted as the main
  thread's work. Since commit 9c31155 sleeps that follow each other within 20 us are one wait (MAIN_WAIT, b: 141). Numbers of "main thread at work" from before are too high by that.
- 2026-12-24: a logic tick is an event of its own (TICK, sub_00253FB8; commit 2fb7d52). The sampler (KZ_MAIN_STACKS) makes the main thread slower: it showed 2.1 to 2.35 ms for a tick of 1.7. Its shares hold, its times do not.
- 2026-12-25 (commit bcf478e, branch feature/slow-draws): draws of 1 ms and more (SLOW_DRAW, with the part that took longest), blocks of card memory (CARD_MEMORY); the log says how long the maps of programs take to grow and the
  texture sets to be searched. Found the one long frame of every minute with it: [[gpu-starved]].
- 2026-12-25 (commit cc463e0): MAIN_AT, where the main thread runs, at every call it makes while jobs are recorded: processor and cycles. With the jobs' own processors: what a job on the other half of its core costs it ([[main-core]]).
