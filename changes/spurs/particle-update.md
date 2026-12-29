---
id: particle-update
title: "KZ_UPDATE_NATIVE: the update of a particle system (wws02) as a whole job in C++, on the game's memory"
digest: "Reads the last update's state, writes the new one elsewhere. Lines that others change: look and line_update, in the program's order. Not in the game yet."
chapter: native
plain: "Every particle system is moved on by a job that copied up to 9 KB in for a few particles, half of the time for none. Now it is C++ that works where the data lies."
gain: "4.9 → 1.3 us a job (on tape)"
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

- Tape `particles` (1,200 jobs): 1,199 natively, 1,195 equal bit for bit by the agent's own check, except bytes that the program never sets. 4.94 to 1.26 us; what is left is mostly the job manager (some 0.8 us).
- **Open:** in the newer player, which writes again what others wrote meanwhile, 1,097 natively and 890 right (translated: 1,198). Being looked into; not in the game before that.

## History and pitfalls

- 2026-12-28: written by a sub-agent from the translated program.
