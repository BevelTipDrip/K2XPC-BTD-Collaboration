---
id: skin-groups
title: "KZ_SKIN_GROUPS: skinning as whole native jobs that take the next ones from the list themselves"
digest: "Job::next takes a neighbour off the job manager's list, before manager(0x44) only. Look at all of a job before it is taken: there is no way back afterwards."
chapter: native
plain: "Getting a body's bones ready was 70 small jobs a frame, each with 18 KB copied first and a trip through the job manager. Now one job reads where the data lies and does the next ones on the list as well."
gain: "PC at 60: skinning jobs 0.26 → 0.09 ms a frame, with the job managers 3.6 → 3.1 to 3.3 in all (three runs); Steam Deck 13.4 → 12.8 (one pair, to be confirmed)"
area: spurs
status: active
default: on
origin: ours
upstream: no
files:
  - runtime/src/skin.cpp
  - runtime/src/native.cpp
  - runtime/src/native.h
symbols:
  - whole
  - wanted
  - meshes_of
  - meshes_done
settings:
  - KZ_SKIN_GROUPS
tests: []
docs:
  - data/skin-groups-2026-12-31.txt
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[deck-battle]]"
depends_on:
  - "[[native-functions]]"
supersedes:
  - "[[skin-native]]"
related:
  - "[[skin-native]]"
  - "[[skin-card]]"
  - "[[particle-groups]]"
checked: 2027-01-02
---

# KZ_SKIN_GROUPS: skinning jobs that take their neighbours

## What it does

With [[skin-card]] a job of wws23 only multiplies matrices and hands them over, but the program still ran round it, 18 KB were copied into its local store, and the job manager took as long again. With `KZ_SKIN_GROUPS=n` the job is whole and native
(it reads list and matrices where they lie), and before it gives back its input it takes the next job off the list, if that is one of these too, up to n in all. Jobs in a row that name the same matrices share them. The lock on which the
card waits is counted down once, by as many.

**`native::Job::next` is for any native job:** `wanted(commands, size, what)` looks at the next entry; if it says yes, the entry is taken as the job manager would take it (docs/SPURS.md, WWS job manager: +72 of the list goes up by one).

## Invariants

- Everything that could be unknown is looked at in `wanted`, before the job is taken: afterwards it is this worker's, and there is no way back.
- Only before `manager(0x44)`: with that call the job manager takes the next job itself.
- The worker's own number in the list (+74 and on) stays at its first job until it is done: the main thread waits by those numbers, so nothing passes for finished too early.
- +70 (announced, by the main thread) and +72 (taken) share a word: change it by compare and swap.
- Whoever brings the lock's count to 0 puts the word at +8 in the place of the jump. No tape shows it; it is in the program (05074).

## Interactions

- `KZ_SKIN_CHECK=1` switches it off: that comparison needs the program round the job.
- A job that looks different is left to its program, which then makes the vertices itself; the log says why, ten lines at most.
- Several bodies' matrices are in the ring once: `SkinMesh.rows` of several meshes may be the same.

## Evidence

[Data](../../docs/data/skin-groups-2026-12-31.txt).

- PC, second level at 60: wws23 0.26 → 0.09 ms, managers 0.60 → 0.41 to 0.45, together 3.63 → 3.05 to 3.28 (three runs; two of the same version lie 0.23 apart). The bridge at 237: no frame over 5 ms in 48 s.
- Steam Deck, at 80 Hz: wws23 0.58 → 0.28 ms (59 → 17 runs), managers 2.34 → 2.04, together 13.4 → 12.8 ms a frame in the second level. In an explosion wws23 0.43 → 0.13; the sum was not lower there (other programs did more in that run).
  Less than expected (some 1.3 at that rate).
- Tapes `level2` and `tasks`: every one of 359,023 words that differ from the program's by rounding is the same as with [[skin-native]]: the same to the last bit.
- `tools/spu/neighbours/neighbours.sh` (15 s): 1.2 million jobs on one list, taken by six workers (four of them also by `next`) while a main thread puts them there: each once. 160 taped jobs in 11 groups against one after another: the same memory, the lock opened.

## History and pitfalls

- 2026-12-31: `next` first gave up when another worker was quicker: 3.1 jobs in a run. Six workers go for the list at once; now it looks at the one behind: 4.9.
- The bones of the job before are the same in 1 to 2 % only: sharing them brings nothing to speak of.
- 2026-12-31: built with the user's go ("combine the skinning jobs the same way in the test version").
