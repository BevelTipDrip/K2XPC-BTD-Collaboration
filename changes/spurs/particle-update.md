---
id: particle-update
title: "KZ_UPDATE_NATIVE: the update of a particle system (wws02) as a whole job in C++, on the game's memory"
digest: "Reads the last update's state, writes the new one elsewhere. Memory that others write: Job::get, once per GET, in the program's order; changes by line_update."
chapter: native
plain: "Every particle system is moved on by a job that copied up to 9 KB in for a few particles, half of the time for none. Now it is C++ that works where the data lies."
gain: "5.1 → 0.8 us a job"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/particle_update.cpp
symbols:
  - enter
settings:
  - KZ_UPDATE_NATIVE
tests: []
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[particles-half]]"
  - "[[particles-before]]"
  - "[[particle-vertex]]"
checked: 2026-12-28
---
## What it does

One job is one particle system for one step of time: waits for the ray answers of the last update (+158), evaluates the curves of each emitter, puts new particles in front, moves the old ones (colour, ray answers, forces, spin, size, age, new
rays, box), leaves out the dead, writes boxes and counts. If something is alive it takes vertex memory, fills in the draw record and queues a wws01 job; if rays were asked for, a wws04 job. About half of all jobs have nothing alive.
Formats (system 384 bytes, effect 3,408, emitter 4,128 + 80 of state, particle 128 or 352, ray 64, answer 80, random numbers): the head of `particle_update.cpp`.

## Invariants

- Rounding toward zero (the job sets the mode itself) and the program's order of operations: equal to the last bit.
- What it cannot do is decided before anything is written or asked.
- wws01 and wws04 are woken by real GETLLAR and PUTLLC, as the runtime watches that line.

## Interactions

- [[particles-before]]: what is overwritten has to be kept for the draw lists first (`keep`). With [[particles-half]] there are half as many of these jobs.
- Left to the translated program: new 352-byte objects, such objects that own something in the scene and end, a hit that is heard, emitters that report to the sound, an emitter's first step, time standing still, more than 16 emitters.

## Evidence

- In the game, second level: 3.11 to 0.79 worker-ms a frame ([data](../../docs/data/native-jobs-2026-12-28.txt)). Alone, with all switches, and in an explosion: no error, pictures as before.
- Tapes, tolerance 0 (`k2xtapes.py play wws02 --tape .. --set KZ_UPDATE_NATIVE=1`): `particles` 1,197 of 1,200 natively, right 1,198 (translated: 1,198), 5.14 to 0.83 us; `level2` 120 of 120, `tasks` 40 of 40. With nothing in the cache 6.3 to 2.1 us.
  Left out of the comparison: bytes that the program never sets (14 in each ray record, whole records after the last ray, six words of a request to the main thread); the player proves that they are such.
- Several workers at once: eight threads on one job up to 4,000 times against the same heap, lists and counters, seven kinds of job, half of them also mixed with the translated program: every job its own place, counters exact, lock free.

## History and pitfalls

- 2026-12-28: written by a sub-agent from the translated program.
- At first it read lines that others change plainly (`j.in`) and counted past `line_update`: 890 of 1,200 right in the player that writes again what others wrote. In the game such reads would mostly have been fine; the tape could not tell.
- The tag calls to the job manager are left out: the bit is touched only by the two calls themselves, and what giving back a tag also does, the job manager does twice between two jobs anyway.
