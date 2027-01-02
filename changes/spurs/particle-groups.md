---
id: particle-groups
title: "KZ_PARTICLE_GROUPS: up to sixteen particle systems in one job, with their light and their vertices"
digest: "One wws02 job does light, updates, vertices of 16 parts. It must never wait for a light: all six workers did, the game froze. After the count no shared data."
chapter: native
plain: "The particles were moved in some 770 tiny jobs a frame, and going from one job to the next took longer than most of the jobs. Now sixteen of them are done in one go."
gain: "PC at 60: 631 → 142 runs, SPU work with its job managers 5.1 → 3.6 ms a frame (one run each); Steam Deck 22.1 → 17.7 (one pair, to be confirmed)"
area: spurs
status: active
default: on
origin: ours
upstream: no
files:
  - runtime/src/particle_groups.h
  - runtime/src/particle_update.cpp
  - runtime/src/feeder.cpp
  - runtime/src/particle_vertices.cpp
symbols:
  - group
  - finish
  - collect
  - vertices_known
settings:
  - KZ_PARTICLE_GROUPS
tests: []
docs:
  - data/particle-groups-2026-12-31.txt
  - data/deck-battle-2026-12-31.txt
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[deck-battle]]"
depends_on:
  - "[[feeder-native]]"
  - "[[particle-update]]"
  - "[[vertices-native]]"
related:
  - "[[probes-native]]"
  - "[[particles-half]]"
  - "[[particles-before]]"
checked: 2027-01-02
---

# KZ_PARTICLE_GROUPS: several particle systems in one job

## What it does

An update of the particles was some 530 jobs of wws02, 140 of wws05 (light) and 110 of wws01 (vertices). Natively most take 1 to 3 us, and the job manager, still the translated program, some 2.5 us from one to the next on the Deck. With 1 the
manager (wws03) puts up to 16 parts (or 256 particles) on one job of wws02, which works out their light, too. With 2 the vertices are made in the job of the update, while the particles are still in the cache. 3 is both. Layout: the head of
`particle_groups.h`.

## Invariants

- The order in a job: light and its lock (+200 of the system), updates, the count of what still runs down by as many, vertices. After the count nothing of the shared parameters may be read: the next update may begin.
- What decides whether vertices are left to wws01 is looked at before the count goes down, for the same reason.
- The count of who reads the light points (par +C8) goes up when the manager opens a job and down after its light: the engine frees the points when it is 0.
- **An update never waits for a light.** If a system's lock is still taken when the vertices are to be made, they go to a wws01 job. Else all workers can stand in such a wait while the job for the light is in the list, and nobody takes it.
- The manager closes the job in hand before it waits for the answers of rays.
- Only when manager and update are both native: the fourth word of the arguments, 0 elsewhere, says where the list lies.

## Interactions

- A part that the native update does not do gets a wws02 job of its own, unknown light one of wws05, unknown vertices one of wws01.
- `tools/linux/deck/read/progruns.py` and the like: light and vertices of particles now count as wws02.

## Evidence

[Data](../../docs/data/particle-groups-2026-12-31.txt), one run each.

- PC, second level, cap 60, ms of worker time a frame: jobs 3.48 → 3.05, job managers 1.61 → 0.53, **together 5.10 → 3.58**; 631 → 142 runs. With 1 alone 4.00. In an explosion all jobs 6.1 → 4.9 ms.
- The bridge at 237 does not tell them apart: 1 % / 0.1 % low 237.0 / 235.4 off, 237.0 / 236.9 on, no frame over 5 ms in 48 s in either.
- Without the game (`tools/spu/groups/groups.sh`): the same parts and lights in the same order in 1,233 manager runs, the same memory after 75 grouped jobs. Not covered there: the vertices of a group and several workers at once; those only in the game.
- **Steam Deck, 60: jobs and job managers together 22.1 → 17.7 ms a frame in the second level, 28.3 → 21.9 in an explosion**; the managers alone 6.6 → 2.9 and 6.7 → 2.7. 60 held in either.
  Not tried: the tank battle.

## History and pitfalls

- 2026-12-31: with 2 alone the game froze in three of three runs; the stacks showed all six workers waiting for a light ([[probes-native]]) that nobody was left to make. 3 did not, but could have if a light had been given back. Mended by never
  waiting there.
- 2026-12-31: built, from what the audit of the Deck's battle found (3.4 of 6 ms between jobs belonged to these three programs).
