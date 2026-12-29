---
id: loads-used
title: "SPU loads: an input that was put off and that its job has had is dropped, not brought into the local store after all"
digest: "Used up only when a job of another program begins or something overlaps it: the next wws05 job may rely on it, as the job manager does not order it again."
chapter: often
plain: "The lighting jobs read their large input where it lies. Afterwards it was copied all the same, 183 KB at a time, only to be written over at once. That copy is gone."
gain: "copied per frame: 43.9 → 24.8 MB; on 1.1.2 alone 69.7 → 62.5 MB"
area: spurs
status: active
default: on
origin: ours
upstream: candidate
files:
  - runtime/src/spu.h
  - runtime/src/spu.cpp
  - runtime/src/spurs.cpp
symbols:
  - Later
  - spu_forget_used
  - spu_settle_for
settings:
  - KZ_SETTLE_ALL
tests: []
docs: []
issues:
  - "[[spu-work-on-the-gpu]]"
depends_on: []
related:
  - "[[light-probes]]"
  - "[[native-functions]]"
  - "[[job-tapes]]"
checked: 2026-12-28
---
## What it does

Upstream's "loads" only notes down some of what the job manager orders for a job (`SpuThread::later`), and brings it when somebody needs it (`settle`). wws05 reads its points, up to 211 KB, in memory, so for it nothing is ever brought. But the
note stayed after the job, and when something was then loaded over a part of that place, `transfer` brought all of it first. Now a note is used up when its job is over, and used ones are dropped without a copy.

On `feature/job-tapes` with a number for each note (`no`) and its program (`of`), as native jobs have such notes, too; the small one for 1.1.2 (branch `pr/loads-used`) has three states: coming, running, over.

## Invariants

- **Used is not gone**: the next job of the same program may count on it. The job manager knows what it loaded last and does not order it again. Dropped only by a job of another program (`spu_forget_used`), or when something overlaps it.
- **The job manager loads for the next job while this one runs**: when a job ends, only the notes that were there when it began are used up.
- A used note is never settled: memory may have changed since, or the place may hold a newer job's data. Bringing it would write old over new.
- A new order is not joined to a used note, even if it continues it.

## Interactions

- [[light-probes]], and every native job that takes inputs with `j.input` ([[native-functions]]), leave such notes.
- `KZ_SETTLE_ALL=1`: as before (only on our branch). KZ_JOBCHECK there puts junk where the notes of other programs were: a job that reads such a place gives another result.

## Evidence

- [Data](../../docs/data/copies-2026-12-28.txt): what is copied per frame, counted in six runs.
- Every 60th job twice, with junk in the places that were not brought: 262,144 jobs, none differs (jc-2, all our switches).
- Three views of 30 s with all our switches: no error, pictures as before (ld-1).
- `pr/loads-used` alone on 1.1.2: another 262,144 jobs, none differs (lu-jc); SPURS suite 627 checks, 0 failed; links for Linux.
- Not measured: what it is worth in frames. On the PC little is to be expected (96 MB of cache); the Deck has 4 MB.

## History and pitfalls

- 2026-12-28: found with KZ_DMASTATS while looking for what fills the Deck's cache. The first fix only kept a job from bringing what was put off for others: 43.9 to 39.5 MB, and wrong in principle, as an old note could be brought over newer data.
