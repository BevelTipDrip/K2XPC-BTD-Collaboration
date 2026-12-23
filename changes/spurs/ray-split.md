---
id: ray-split
title: "KZ_RAY_SPLIT: a ray job (wws04) with many rays is cut into pieces, and workers with nothing to do cast them"
digest: "Crashed the game 2026-12-23, then guarded: pieces read a copy of the rays made at the job's start; other stores are refused. A piece ends at the +0x44 call."
area: spurs
status: active
default: off
origin: ours
upstream: candidate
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
- The number of rays is put back after the run: the job manager may keep the parameters for the next job.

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
- **Why the ray was garbage is not known.** Read in wws02 and wws04: the particle update writes the rays before it queues the job,
  and waits for the counter of a block's last job before it goes on with the block; the room given to a piece fits the program's caches and
  heap. That speaks against both explanations left: rays written over in main memory while the job runs, or in the piece's
  local store. The copy is safe against the first, the refusal stops the second, and the log tells which it is.
- The guard alone, with stand-in data: 0 wrong, the crash's own store among the refused ones. The rule for valid transfers,
  now `spu_dma_fits`, against the old expression: 20 million cases, the same.
- Suites pad, text and renderer with the copy: 0 failed. The SPURS suite still has not been run on this branch.
- **With the copy: not run in the game yet.** Estimate, from the jobs of run aside-1 replayed: the longest tenth of the main thread's waits
  6.9 ms, about 3.7 with pieces of 32 ([data](../../docs/data/aside-2026-12-23.txt)).

## History and pitfalls

- 2026-12-23: built on branch `feature/ray-split`, from `feature/ray-upper-limit` (card particle-rays, whose test is removed).
- 2026-12-23: crashed the game (Evidence); the copy, the refusal and their log lines added, `n` at most 256.
