---
id: particle-update
title: "KZ_UPDATE_NATIVE: the update of a particle system (wws02) as a whole job in C++, on the game's memory"
digest: "Reads the last update's state, writes the new one elsewhere. Memory that others write: Job::get, once per GET, in the program's order; changes by line_update."
chapter: native
plain: "Every particle system is moved on by a job that copied up to 9 KB in for a few particles, half of the time for none. Now it is C++ that works where the data lies."
gain: "5.1 → 0.8 us a job; nothing is given back any more (131,000 in two minutes before)"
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
checked: 2027-01-01
---
## What it does

One job is one particle system for one step of time: waits for the ray answers of the last update (+158), evaluates the curves of each emitter, puts new particles in front, moves the old ones (colour, ray answers, forces, spin, size, age, new
rays, box), leaves out the dead, writes boxes and counts. If something is alive it takes vertex memory, fills in the draw record and queues a wws01 job; if rays were asked for, a wws04 job. About half of all jobs have nothing alive.
Formats (system 384 bytes, effect 3,408, emitter 4,128 + 80 of state, particle 128 or 352, ray 64, answer 80, random numbers): the head of `particle_update.cpp`.

## Invariants

- Rounding toward zero (the job sets the mode itself) and the program's order of operations: equal to the last bit.
- What it cannot do is decided before anything is written or asked.
- wws01 and wws04 are woken by real GETLLAR and PUTLLC, as the runtime watches that line.

- The lock of the sound's list (+18) is held from the first heard hit to the last of a job, and nobody waits for another job while holding it.
- All requests of ends come before the first request to move.

## Formats of the kinds added on 31 December

- **Emitter's state:** +0: 0 begins, 1 emits, 2 waits, 3 over; +40 the sound has it, +44 its number, +48 a name made from the number.
- **Emitter:** +C bit 20 a ball, 2 the corners of a box; +58 how long it emits, +68 how long it waits, each followed by how far that may differ; +1010 it has a sound. After a burst it begins again with a first step; it is over if +38 is 0 and its time is 0 or endless.
- **The sound's list** (parameters +8): +8 bytes used of 16 KB, +C count, +10 where, +14 address of the next number, +18 lock. An emitter's message, 48 bytes: 1, size, what (0 begins, 1 goes on, 2 over), number, name, emitter, +20 where it was. A hit's, 80 bytes: 2, size, +10 where, +20 wall,
  +30 direction, +40 the effect's sound (+C7C). A hit is heard if +C80 and +C7C are set and the speed is over +C84.
- **Requests to the scene:** 96 bytes each from scene +160, counted at +30160: +0 what, +10 whom. 2 (+C4) and 6 (+D0) when an object ends, 5 a system has new ones (+7C), 8 move, with a matrix at +20. What the main thread does with 2, 5 and 6 is not known.
- **Effect +A20, with objects:** place, speed and turn are in the system's space. At the end of each step the object's matrix (+E0) is put into the world with the system's own (object +20); the one at birth (+80), the rays and the hits stay as they are, the program does not turn them.
- **Requests 4 and 3:** what belongs to an object at +C8 goes on for a step (+14 its length; directly after that object's 8), and the object has ended. Order for one object: 2, 3, 6.
- **Time stands still** (+E0 equal to +D0, the pause menu): the whole job is done, but nothing ages or ends, the places before are not written again, and each emitter leaves out two draws of random numbers. What ends where it hits (+C69) stays in the list as dead until time goes on.
- **New object:** +C0 is the next entry of the effect's list (+88 count, +8C address), in turn; +80 its matrix at birth. It asks for a ray at once.

## Interactions

- [[particles-before]]: what is overwritten has to be kept for the draw lists first (`keep`). With [[particles-half]] there are half as many of these jobs.
- **Left to the translated program since the evening of 31 December: nothing that the game has shown.** What no tape shows goes back: an emitter with a sound and spots (+CA8), objects without a ray each, emitters with (+C: 40), more than 16 emitters, vertices of kind 2, time that runs backwards. (Objects with an owner at +C8, effects with (+A20) and time standing still are native since 1 January 2027: Blood Meridian and the pause menu.) The log line `KZ_UPDATE_NATIVE: n left to the program` names the reasons.
- `KZ_TAPE_RARE=1` records only updates that would be given back ([[job-tapes]]).

## Evidence

- In the game, second level: 3.11 to 0.79 worker-ms a frame ([data](../../docs/data/native-jobs-2026-12-28.txt)). Alone, with all switches, and in an explosion: no error, pictures as before.
- Tapes, tolerance 0 (`k2xtapes.py play wws02 --tape .. --set KZ_UPDATE_NATIVE=1`): `particles` 1,197 of 1,200 natively, right 1,198 (translated: 1,198), 5.14 to 0.83 us; `level2` 120 of 120, `tasks` 40 of 40. With nothing in the cache 6.3 to 2.1 us.
  Left out of the comparison: bytes that the program never sets (14 in each ray record, whole records after the last ray, six words of a request to the main thread); the player proves that they are such.
- Several workers at once: eight threads on one job up to 4,000 times against the same heap, lists and counters, seven kinds of job, half of them also mixed with the translated program: every job its own place, counters exact, lock free.

## History and pitfalls

- 2026-12-28: written by a sub-agent from the translated program.
- 2026-12-31: the rest, by a sub-agent, after the count of what is given back ([data](../../docs/data/cheaper-work-2026-12-31.txt), 2 and 4e; each such job loads 150 KB of program). Six tapes, tolerance 0: as often right as the translated program (blast-rare 2,468 of 2,500, bridge-rare 2,291 of 2,500, bridge-updates 3,905 of 4,000, particles, level2, tasks as before), 8 to 11 us to 1.2 to 2.0. 30,000 changed jobs: one differs, in a number nobody uses. Eight workers on the same lists, 324,000 runs: 0 wrong.
- Found with it: an object that stays where it hits (+C68) got the place of the hit as its place before the step. No older tape had one.
- 2027-01-01: **objects with an owner (+C8), effects in their system's space (+A20), and time standing still**, by a sub-agent ("Yes, you can work on those three rewrites"). In Blood Meridian one job in five went back for the first two ([data](../../docs/data/blood-meridian-2026-12-31.txt)). Tape `blood-updates`: 2,500 of 2,500 natively, as often right as translated (2,412), 6.8 to 1.4 us. Changed jobs 42,000, groups with their vertices 241, eight workers 530,000 runs: 0 wrong. In the game on the PC (a fight there, then the pause menu): nothing given back.
- Pitfall: the fourth numbers of places and of a ray's way hold anything, also what is no number for the processor.
- At first it read lines that others change plainly (`j.in`) and counted past `line_update`: 890 of 1,200 right in the player that writes again what others wrote. In the game such reads would mostly have been fine; the tape could not tell.
- The tag calls to the job manager are left out: the bit is touched only by the two calls themselves, and what giving back a tag also does, the job manager does twice between two jobs anyway.
