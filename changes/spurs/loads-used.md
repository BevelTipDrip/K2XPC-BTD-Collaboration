---
id: loads-used
title: "SPU loads: an input that was put off and that its job has had is dropped, not brought into the local store after all"
digest: "The job manager does not order again what is still in a buffer, also after jobs of other programs: a note stays until something else is at its place."
chapter: often
plain: "The lighting jobs read their large input where it lies. Afterwards it was copied all the same, 183 KB at a time, only to be written over at once. That copy is gone."
gain: "copied per frame: 43.9 → 26 MB; Steam Deck 52.8 → 56.7 fps (one run each)"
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
  - use_of
settings:
  - KZ_SETTLE_ALL
  - KZ_LOADS_CHECK
  - KZ_FORGET_ALL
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
note stayed after the job, and as soon as a job of another program came, or something was loaded over a part of that place, all of it was brought first. Now such a note stays without a copy, and is dropped when something else comes to its place.

On our branches (`feature/native-jobs`) with a number for each note (`no`) and its program (`of`), as native jobs have such notes, too; the small one for 1.1.2 (branch `pr/loads-used`) has three states: coming, running, over.

## Invariants

- **Used is not gone**, also after jobs of other programs: a buffer that still holds the same address and size is not ordered again ("kept", docs/SPURS.md). The sound's programs hand the mix, its buses and their block on like this. Before each
  job `use_of` (small one: `wanted`) looks into the job manager's lists (12E0, DF0, 11B0, EB0): this very input: read in place or brought; something else at that place: dropped; nothing: stays.
- **The job manager loads for the next job while this one runs**: when a job ends, only the notes that were there when it began are used up.
- What was never brought is not put back over what a native job has written in memory: `load` with `put`. Such a job uses `Job::inout`, never `at()`.
- A new order is not joined to a used note, even if it continues it.

## Interactions

- [[light-probes]], and every native job that takes inputs with `j.input` ([[native-functions]]), leave such notes.
- `KZ_SETTLE_ALL=1`: as before (only on our branch). KZ_JOBCHECK puts junk where notes of earlier jobs are: a job that reads such a place gives another result.
- `KZ_LOADS_CHECK=1`: before each job, is what the job manager believes to be in its buffers there, or noted? Images of programs always differ (the parts that nobody reads are left out), and the mix of the sound is newer than memory.

## Evidence

- [Data](../../docs/data/copies-2026-12-28.txt): what is copied per frame.
- KZ_LOADS_CHECK, second level: the points noted for all of 1.17 million jobs of wws05 (ours) and 1.22 million (`pr/loads-used`).
- Every 60th job twice: 262,144 jobs each, none differs (earlier rule: jc-2, lu-jc; as it is now, on 1.1.2: lu-jc2).
- `pr/loads-used`: SPURS suite 627 checks, 0 failed; links for Linux. `feature/native-jobs`: all four suites, 0 failed.
- **On the Steam Deck**, standing in the second level at full particle rate: 52.8 to 56.7 fps, turning 56.5 to 57.3, one run each ([data](../../docs/data/deck-native-2026-12-28.txt)). Not measured on the PC (96 MB of cache; the Deck has 4).

## History and pitfalls

- 2026-12-28: found with KZ_DMASTATS while looking for what fills the Deck's cache. First: a job brings only its own inputs: 43.9 to 39.5 MB, and wrong in principle, as an old note could be brought over newer data.
- Second: a note is gone as soon as another program has a job. 24.8 MB, no difference in 524,288 jobs run twice, and still wrong: the sound agent read in the job manager's code that a later job may count on it. KZ_JOBCHECK could not see it, as
  both runs find the same. In the game it did no harm so far: the points were ordered anew for all of 1.12 million jobs (lc-old).
