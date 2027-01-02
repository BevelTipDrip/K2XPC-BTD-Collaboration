---
id: feeder-native
title: "KZ_FEEDER_NATIVE: the particle manager (wws03), which hands out the update's jobs, as a whole job in C++"
digest: "Counters, locks and both job lists exactly as the program: wws02 and a second manager work on the same lines. A job goes into the list before anybody is woken."
chapter: native
plain: "One job hands out the 400 to 600 small jobs of each particle update, and every frame waits for it. It copied 4 MB in 10,000 pieces for that."
gain: "880 → 107 us a run (on tape)"
area: spurs
status: active
default: on
origin: ours
upstream: candidate
files:
  - runtime/src/feeder.cpp
symbols: []
settings:
  - KZ_FEEDER_NATIVE
tests: []
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
depends_on:
  - "[[native-functions]]"
supersedes:
  - "[[particle-feeders]]"
related:
  - "[[particle-feeders]]"
  - "[[particle-update]]"
checked: 2026-12-28
---
## What it does

One run per particle update: decides for each system whether it is left out, kept as it is (not drawn in the last frame and at rest) or moved on; lays out the new parts, takes vertex memory, puts one wws05 job (light at the system) and one
wws02 job per part into the lists, and sends the engine's requests (box, moved on, give back, child ended). Some 145 systems moved on a run. Formats (parameters 288 bytes, system 560, effect, part 384): the head of `feeder.cpp`.

## Invariants

- The count of what still runs (+C) goes up by 4000 at the start and down as the very last step.
- The ready count is not stored again when it already stands at 8: whoever sets it to 0 looks at the list once more. That needs the order that is there: first the job, then the look.
- Reads near what others write by `Job::get` or `look`, changes by `line_update`.
- More than 64 parts in one system stops with a message: the program would write over its own stack there.

## Interactions

- [[particle-feeders]]: two at once, half of the list each (535 to 43 us each on tape). One native one takes about as long as each of two translated ones, so the second is not worth its place: one is enough (Evidence), and the table sets `KZ_PARTICLE_FEEDERS=1`.
- [[particle-groups]]: sixteen parts to a job, and no jobs for light. [[particle-update]]: the jobs it hands out. [[particles-before]]: what the draw lists see meanwhile. [[particles-half]]: vertex blocks of the port's own; only reads the description it is given; not on any tape.
- The transfer tags that the program takes and gives back in its loop (1,200 a run) are not asked for.

## Evidence

- Tapes: `level2` 93 of 93 and `tasks` 40 of 40 natively and right, 780 to 880 us to 102 to 107; with nothing in the cache 920 to 1,240 against 150 to 190. Some 140 KB a job are not compared: the program never sets them (three runs with other rubbish).
- 990 jobs with everything changed at random: equal. 1.25 million jobs handed out by two managers to three workers: none lost, doubled or left.
- In the game, all six native programs: second level, two views, and an explosion (fe-1 to fe-3): no error; 0.69 to 0.10 worker-ms a frame. **One manager is enough:** 1 % / 0.1 % low, shooting, 158 / 144 with one, 156 / 140 with two. (Corrected 2026-12-29: that run had no explosion, the route was played wrongly; with one, all ten together: ex-10, no error.)

## History and pitfalls

- 2026-12-28: written by a sub-agent in 58 minutes from the translated program.
