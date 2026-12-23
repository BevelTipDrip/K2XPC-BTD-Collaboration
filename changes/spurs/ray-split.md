---
id: ray-split
title: "KZ_RAY_SPLIT: a ray job (wws04) with many rays is cut into pieces, and workers with nothing to do cast them"
digest: "A piece ends at the context's +0x44 call: after it the job's counter goes up, once per job. The owner's local store must not change while pieces are out."
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/spurs.cpp
  - runtime/src/spurs.h
  - runtime/src/share.h
  - runtime/src/audit.h
symbols:
  - RayJob
  - ray_ext
  - help_rays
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

`KZ_RAY_CHECK=n`: the first n such jobs are cast again whole and every hit compared; the log has the outcome
(`KZ_RAY_CHECK: ...`). For a first run; it doubles those jobs' time. With `KZ_WAITS_JOBS=1`: events RAYS (a job) and
RAY_PIECE (a piece: whose, by whom), counters RAY_CASTS and RAYS_HELPED; `k2xlist.py` prints them.

## Invariants

- The job's counter (+0x0C of its parameters) goes up once, after all its rays: a piece never gets past the +0x44 call.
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
- **Not run in the game yet.** Estimate, from the jobs of run aside-1 replayed: the longest tenth of the main thread's waits
  6.9 ms, about 3.7 with pieces of 32 ([data](../../docs/data/aside-2026-12-23.txt)).

## History and pitfalls

- 2026-12-23: built on branch `feature/ray-split`, from `feature/ray-upper-limit` (card particle-rays, whose test is removed).
