---
id: ray-split
title: "KZ_RAY_SPLIT: a ray job (wws04) with many rays is cut into pieces, and workers with nothing to do cast them"
digest: "Never write a job's parameters after its first call to the job manager: they become the next job's (crashed twice). A piece ends at the +0x44 call."
chapter: split
plain: "A job could have hundreds of rays, and one worker cast them all while the main thread waited. Now idle workers take pieces of 32."
gain: "the main thread's wait in long frames 2.95 → 1.15 ms"
area: spurs
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/spurs.cpp
  - runtime/src/spurs.h
  - runtime/src/share.h
  - runtime/src/spu.h
  - runtime/src/spu.cpp
  - runtime/src/audit.h
symbols:
  - RayJob
  - ray_ext
  - help_rays
  - ray_dma
  - spu_dma_fits
  - Shares
  - Shared
  - policy_ext
  - worker_main
settings:
  - KZ_RAY_SPLIT
  - KZ_RAY_CHECK
tests: []
docs: []
issues:
  - "[[gpu-half-busy-uneven-frames]]"
  - "[[spu-work-on-the-gpu]]"
depends_on:
  - "[[wait-audit]]"
related:
  - "[[wake-few]]"
  - "[[particle-rays]]"
checked: 2026-12-23
---
## What it does

The long frames wait until the last ray job of the particles is done. A ray costs about 10 us whatever job it is in, but a
few jobs have hundreds, and one worker casts them one after another. `KZ_RAY_SPLIT=n` (off unless set; 32 to begin with):
of a job with more than n + 1 rays, all but the first are cut into pieces of n. The job's worker takes pieces, and so do
workers of **both** groups that have nothing else to do. When all are done the job itself runs, as the job manager started
it, with its first ray only, and reports.

A piece runs the same program in a local store of its own (`Worker::rays`): a copy of the program and of its parameters,
with other rays and number of rays, and a context whose two calls lead to us: +0x34 (room for heap and stack) and +0x44
(room given back), where the piece ends.

The pieces get their rays from a copy made when the job starts (`Worker::ray_copy`), and their numbers of hits go into that copy
until all are done; only the results go straight to main memory. `SpuThread::dma` (null for every other thread) sees a piece's
transfers first: a store that is not the result of one of its own rays, or a read with impossible parameters, is refused and
logged, and the job then runs whole, as if it had not been cut. Log lines, all starting `KZ_RAY_SPLIT:`:
- `... were written over while their job ran`: main memory no longer has the rays as they were at the start.
- `rays a to b of n: PUT ... refused`: with the piece's own rays, the copy and main memory side by side.
- `rays changed in a piece's local store` / `has no place for its results when the job starts`.

`KZ_RAY_CHECK=n`: the first n such jobs are cast again whole and every hit compared; the log has the outcome
(`KZ_RAY_CHECK: ...`). For a first run; it doubles those jobs' time. With `KZ_WAITS_JOBS=1`: events RAYS (a job) and
RAY_PIECE (a piece: whose, by whom), counters RAY_CASTS and RAYS_HELPED; `k2xlist.py` prints them.

## Invariants

- The job's counter (+0x0C of its parameters) goes up once, after all its rays: a piece never gets past the +0x44 call.
- A job reads its rays once, at its start (up to 256 at a time); a piece must not read them later from main memory.
- The job's own local store does not change while there are pieces: they copy the program and the parameters from it.
- Pieces are offered before the bells ring, and a worker reads its bell before it looks for pieces: no offer is slept over.
- A worker looks for work of its own first; a piece (n rays, some 0.35 ms at 32) is what it can be late by.
- `looking` (wake-few) is given up before a piece is taken, and the bell looked at again.
- Nothing is written to the job's parameters after its first call to the job manager: from the +0x44 call on they can be the next job's.

## Interactions

- wait-audit: the readers know kinds by number: RAY_PIECE is 34. RAYS_HELPED has the place that RAYS_NONE had for an hour.
- `KZ_ASIDE` (upstream's) decides which group runs the ray jobs; the pieces go to both groups whatever it says.

## Evidence

- **Read in the code** (1.29, wws04): 04030 copies the parameters and asks for room, 042A8 fetches, casts and stores batch by
  batch, 046F0 raises the counter. A ray's results and number of hits go to addresses in the ray itself; nothing is summed
  up over a job. It does not read its SPU number.
- `share.h` alone, with stand-in work: 6 owners, 8 helpers, 1.7 million jobs, 338 million items, each done once, 58 % by
  helpers. (AddressSanitizer does not start on this Windows build.)
- Suites pad, text and renderer: 0 failed. **No suite runs wws04**, and the SPURS suite has not been run on this yet.
- **Run by the user 2026-12-23 01:37** (`KZ_ASIDE=1,KZ_RAY_SPLIT=32,KZ_RAY_CHECK=1000`, before the copy): crashed about 1.2 s
  after the first cut jobs: `SPU 04000009 (wws04): invalid DMA: PUT lsa 20880 ea 340400AF size 415431B0`.
  - Found: the place in local store is that of the results of a piece of 31 or 32 rays, so it was a piece, not the check. The
    address and the number of hits come out of the ray itself (+52, +60), so that ray was garbage.
  - Until then `KZ_RAY_CHECK` had cast 512 jobs again whole: 31,871 rays, 11,531 hits, **0 rays with another number of hits**;
    other words of a result differ (9, 16, 18 of 20: looks like padding, not proven).
- **Run by the user 2026-12-23 01:56** (`KZ_ASIDE=1,KZ_RAY_SPLIT=32`, with the copy): crashed 0.36 s after the first cut jobs,
  this time in a job that was not cut. The log line before it: `ray 3 of 127 ... has no place for its results when the job
  starts`, that ray all zeros.
- **Cause, found: our own code gave the next job the number of rays of the cut job before it.** Recorded in that run: the SPU that
  crashed (04000006) had ended a cut job of 127 rays 0.13 ms before; its next job then claimed 127 rays and had 3.
  - Read in policy0: a job's parameters lie in the list of commands at 0xC00. The +0x44 call (01840), made before the job ends,
    may load the next list to the same place (03098). We put the number back after the job.
  - It explains both crashes, and that `KZ_RAY_CHECK` found nothing: the cut jobs themselves were right. The first crash is
    inferred from this one (no jobs were recorded there).
  - Now put back at the job's first call (+0x34), when the program has copied its parameters (045C4) and never reads them again.
- **Found and corrected 2026-12-23 (branch `work`): the copy and the refusal did not see plain transfers.** `spu_transfer` (`runtime/include/kz/spu_context.h`) makes
  those of 32 bytes to 16 KB itself, so a piece reads its rays from main memory after all and stores its results unchecked; `SpuThread::dma` gets
  the numbers of hits (4 bytes) and transfers with impossible parameters. What keeps it right is the corrected cause of the crashes: in all runs since
  (some 165,000 frames in levels) not one ray had changed in main memory while its job ran (`were written over`: never logged). Now the pieces'
  thread has no `SpuContext::mem`, as task-footprint does; what that costs is not measured yet. SPURS suite with it: 0 failed (it does not run wws04).
- **Repeated 2026-12-23, three runs each in turns, on 1.0.9, the check complete** ([data](../../docs/data/auto-2026-12-23.txt)): smoky view 1 % low 122 122 122 fps against 114 114 116
  without, 0.1 % low 116 115 112 against 104 104 107, frame to frame p99 1.90 1.86 1.90 against 2.19 2.07 2.07 ms: every run better than every run. Light view: better in
  the middle (1 % low 158 against 141), not in every run.
- The guard alone, with stand-in data: 0 wrong, the crash's own store among the refused ones. The rule for valid transfers,
  now `spu_dma_fits`, against the old expression: 20 million cases, the same.
- Suites pad, text and renderer: 0 failed. SPURS suite (the user's go, 2026-12-23): switch off, 32, and 32 with `KZ_ASIDE=1`:
  8.6 million checks each, 0 failed. It does not run wws04.
- **Run by the user 2026-12-23 02:02** (`KZ_ASIDE=1,KZ_RAY_SPLIT=32`, cause corrected; [data](../../docs/data/ray-split-2026-12-23.txt)):
  about 11,000 frames in the level, no crash, none of the log lines above. Beside `KZ_ASIDE=1` alone, one run each:
  - main thread's waits for the rays: 2.95 to **1.15 ms** in the longest 5 % of frames; a wait over 1 ms: p50 / p90 3.68 / 5.80 to
    2.84 / 4.10 ms; longest ray job 8.7 to 4.5 ms.
  - 1 % / 0.1 % low 108.7 / 97.0 to 113.1 / 102.5 fps; by parts of 1500 frames 100.5-118.6 to 112.0-116.1. Frame to frame p99
    2.41 to 2.39 ms. Small, and one run: within what two runs can differ by.
  - Of the rays of the pieces 21 % were cast by another worker than the job's, 6 % by workers 0 to 5.
- Estimate before that run, from the jobs of run aside-1 replayed: the longest tenth of the main thread's waits
  6.9 ms, about 3.7 with pieces of 32 ([data](../../docs/data/aside-2026-12-23.txt)).

## History and pitfalls

- 2026-12-23: built on branch `feature/ray-split`, from `feature/ray-upper-limit` (card particle-rays, whose test is removed).
- 2026-12-23: crashed the game (Evidence); the copy, the refusal and their log lines added, `n` at most 256.
- 2026-12-23: crashed again with the copy; its log line gave the cause (Evidence). The copy and the refusal stay: a job reads its
  rays at its start too, and a wrong piece then costs time, not the game.
- 2026-12-24: in the series for upstream `share.h` is called `pieces.h`: the Linux version of 1.1.0 has a system header stand-in of the first name.
