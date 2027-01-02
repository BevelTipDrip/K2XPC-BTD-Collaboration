---
id: decals-first
title: "KZ_DECALS_FIRST=1: while the main thread waits for the decals' jobs, their queue goes first"
digest: "Raises jm_gfx only while the main thread waits in sub_45AA00. On without particles-before since f495187: the native particle update is no longer the long wait."
chapter: waits
plain: "The main thread waited 0.9 ms a frame for 0.1 ms of decal work that stood in line behind 500 particle jobs. While it waits, the decals' list goes first."
gain: "in December, with particles-before: frame 4.5 → 4.2 ms, 1 % low 170 → 182 fps; not measured alone since the rewrites"
area: runtime
status: active
default: on
confirm: "look: bullet and scorch marks"
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/decals.cpp
  - runtime/src/spurs.cpp
  - runtime/src/spurs.h
symbols:
  - sub_0045AA00
  - spurs_first
  - prio_of
settings:
  - KZ_DECALS_FIRST
tests: []
docs:
  - data/decals-first-2026-12-24.txt
issues:
  - "[[main-thread-waits]]"
depends_on: []
related:
  - "[[particles-before]]"
  - "[[particle-feeders]]"
  - "[[queue-stages]]"
  - "[[wait-audit]]"
checked: 2027-01-02
---
## What it does

At the start of a frame some 11 small jobs (wws00, Gfx.DecalUpdate, 0.1 to 0.2 ms together) work on the decals, in the workload jm_gfx. Before the draw lists the main thread waits for them: sub_45AA00, for each set of decals, looks
at its state (+256: 0 nothing, 1 running, 2 done) once a microsecond.

About six ran at once; the rest was left until the particle update was done, 1.25 ms after its start: jm_particles has the higher priority, and the same workers (0 to 5) take both. **The main thread stood still 0.94 ms (smoky) and
0.92 ms (light) of every frame for 0.1 ms of work.**

With `KZ_DECALS_FIRST=1` jm_gfx goes before all other workloads for as long as the main thread waits there (priority inheritance): `spurs_first` sets it and wakes two workers, `prio_of` answers 0.

## Invariants

- Only while the main thread waits: jm_gfx also has skinning and particle vertices, which must not hold up the particle update for longer.
- After 20 ms the engine's own loop takes over, so a job that never ends hangs as before, not worse.

## Interactions

- **On without [[particles-before]] since 2027-01-01** (f495187): with the rewrites the particle update is no longer the long wait behind it. Not measured by itself since.

- **In December it won nothing alone:** the main thread then waits at the next place, for the particle update (sub_4E0E00), 0.98 ms and not 0.20. [[particles-before]] removes that one. And that one alone won nothing for the same reason.
- The game's side then has time in hand, and the command thread is the limit: [[queue-stages]] helps now.

## Evidence

**On 1.1.0, one thread for the queue (2026-12-24, 17:09; one run, [data](../../docs/data/series-second-half-2026-12-24.txt)):** with [[particles-before]] Corinth Sands towards the smoke 190 to 196 fps, 1 % low 155 to 160; second level nothing.
[Data](../../docs/data/decals-first-2026-12-24.txt). Smoky view, 35 s a view; "all": with KZ_PARTICLES_BEFORE=2, KZ_QUEUE_STAGES=1, KZ_STAGES_CORE=5.

| smoky | before (two runs) | all (two runs) | without the stages (one run) |
|---|---|---|---|
| middle frame | 4.48, 4.53 ms | 4.22, 4.21 (RTSS's limit) | 4.26 |
| 1 % / 0.1 % low, before the limiter | 170 / 148, 169 / 149 fps | 183 / 158, 181 / 159 | 189 / 169 |
| frame to frame p99, before the limiter | 1.95, 1.85 ms | 2.10, 2.09 | 1.37 |
| 1 % low, presents (after the limiter) | 174, 172 fps | 224, 223 | 195 |
| frame to frame p99, presents | 1.58, 1.61 ms | 0.44, 0.50 | 0.82 |

- Light view: presents flat in all (236 to 237 fps); before the limiter 1 % / 0.1 % low 214 / 209 and 213 / 200 before, 209 / 192 and 208 / 188 with all, 213 / 204 without the stages.
- Waits of the main thread, smoky, ms a frame: decals 0.95 to 0.09, particles 0.20 to 0.06, draw lists 1.46 to 0.60; then it waits for the command side (1.4).
- Draws as before, no flashing, pictures with smoke, fire and debris. SPURS suite with and without: 0 failed (it does not run this).

## History and pitfalls

- 2026-12-24: found by sampling the main thread: 1.0 ms a frame outside the game's code under sub_51B7B8, in a function known only by its stack frame of 2,016 bytes. The wait recorder had left it out, as each sleep is 1 us ([[wait-audit]]).
- On in the versions the user has played since 2026-12-26; bullet marks and scorch marks were not looked at by themselves.
