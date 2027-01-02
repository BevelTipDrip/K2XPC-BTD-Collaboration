---
id: ray-memory
title: "KZ_RAY_MEMORY: particle rays answered from surfaces hit lately and from one long ray along a particle's way"
digest: "Off since ray casts are native: it costs more than it saves. Only hits are kept as surfaces. Check a change with KZ_RAY_MEMORY_CHECK=1 first."
chapter: often
plain: "Every particle asked the world what it hits in every frame: 230 times a second instead of the console's 30. Now it asks about every 33 ms; in between, the surface it hit last or one longer ray answers."
gain: "with translated ray casts about 64 % fewer rays, SPU work 49 → 42 ms a frame; with native ones none, off since 31 December"
area: spurs
status: active
default: off
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/ray_memory.h
  - runtime/src/spurs.cpp
  - runtime/src/spurs.h
  - runtime/src/audit.h
symbols:
  - RayMemory
  - RayJob
  - remember
  - doubt
  - foresee_more
settings:
  - KZ_RAY_MEMORY
  - KZ_RAY_MEMORY_CHECK
tests: []
docs: []
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[gpu-half-busy-uneven-frames]]"
depends_on:
  - "[[ray-split]]"
related:
  - "[[particle-rays]]"
checked: 2026-12-31
---
## What it does

Every particle casts a ray in every drawn frame, about 1,000 a frame at 10 us each: five times as often at 160 fps as at the 30 the game was made for. `KZ_RAY_MEMORY=ms`
(off unless set; 33, a frame of the console) casts most of them only about that often, spread over the frames (0.6 to 1.4 times the age, at random):

1. **Surfaces.** Half of the rays are of particles that lie on the ground and cast the same 1.5 cm down again and again. A hit is kept as a point and a normal with its 80 bytes of
   result. A ray that starts within 5 mm of the one that found it and meets that plane within 5 mm of the point gets that result, with its own distance.
2. **Long rays.** A particle in the air casts from where it is to where it will be, lowered by its radius (1 to 2 cm). So its next ray starts that much above the end of the one
   before, which gives radius and way. One ray along the way for about 33 ms then answers "nothing hit" while the particle keeps within 1 cm of it.
3. Where the long ray hit something within the length of the short one or a radius and 1 cm behind it, the short one is cast too (second round).

## Invariants

- The first ray of a job is the job's own (ray-split's way, with its rule on the job's parameters).
- Nothing is written to a ray's number of hits in main memory before all rounds are done; a refused transfer makes the job run whole, as with ray-split.
- What a surface or a way says is geometry, not one particle's: any ray may use it.
- By the geometry a particle does not fall through, as the long ray follows its centre; it can sink in by up to its radius, for up to 46 ms [inferred; to be seen in a play test].

## Interactions

- `KZ_RAY_SPLIT`: what is left to cast is cut into pieces as before; without it the job's worker casts all of it.
- wait-audit counters RAYS_KNOWN, RAYS_FREE, RAYS_AGAIN.
- Things that move (doors, vehicles): seen up to 46 ms late, about a frame of the console.

## Evidence

- **What a ray is** (from a temporary recording of 400 frames, 405,321 rays, taken out again): start at +0, end at +16, results' address +52, most hits +56 (always 1), hits +60; result: normal +0, how far
  along the ray +16. 50 % hit; of the hits 93 % go straight down.
- **Before it went in**, the recording run through `ray_memory.h` outside the game: 36.7 % from surfaces (0.013 % wrong), 26.6 % from long ways, 36.7 % cast; 0.27 us a ray.
- **`KZ_RAY_MEMORY_CHECK=1`** (every ray cast and compared, both views): 5.94 million rays, 2.37 million from surfaces: 336 hit nothing when cast, 1,868 off by more than 5 mm; 1.46 million
  said free by a long ray: 34,201 (2.3 %) hit something when cast, by the geometry mostly grazing by up to the radius [inferred].
- **Runs 2026-12-23** ([data](../../docs/data/rays-memory-2026-12-23.txt)), one each, turns of off and on with `KZ_ASIDE=1,KZ_RAY_SPLIT=32,KZ_LIGHTS_EARLY=1`:

| | light: 1 % / 0.1 % low, frame to frame p99 | smoky: p50, 1 % / 0.1 % low |
|---|---|---|
| off (surfaces run) | 141 / 131 fps, 2.00 ms | 6.43 ms, 124 / 111 fps |
| surfaces only | 205 / 169 fps, 0.87 ms | 6.13 ms, 121 / 113 fps |
| off (both run) | 171 / 141 fps, 1.67 ms | 6.26 ms, 128 / 119 fps |
| **surfaces and long rays** | **215 / 193 fps, 0.51 ms** | **5.77 ms**, 131 / 120 fps |
| for comparison: no rays at all ([[particle-rays]]) | 209 / 190 fps, 0.67 ms | 5.44 ms, 131 / 120 fps |

**Corrected 2026-12-23, 20:50** (the user: "I'm not seeing the same .1% lows you say you measured"): the light view's numbers above were taken where the present call returns, **after** RTSS's limiter at 237, which hides
  what is shorter than the time in hand. Before it, as RTSS's own graph shows it, [data](../../docs/data/before-limiter-2026-12-23.txt): off 154 / 131 fps, 2.60 ms, 16.3 frames a second more than 1 ms over the middle;
  **on 167 / 150 fps, 2.28 ms, 7.8 a second**; surfaces only 139 / 131 to 164 / 146 fps. A real gain, much smaller than the table says. The smoky view's numbers are the same at both places.
- **Played by the user** 20:39 to 20:41, two minutes: ran through, no line of the ray memory in the log but the two at its start. Before the limiter 1 % / 0.1 % low 150 / 133, 137 / 115 and 140 / 124 fps in three
  stretches of the light view. The spikes left come with the 15 Hz tick. Whether particles look right: not said.
- **35 s a view, 22:14** ([data](../../docs/data/long-runs-2026-12-23.txt)), before the limiter, all else on: smoky 1 % / 0.1 % low 126 / 111 without it, **133 / 121** with it (40 s: 138 / 124), p50 6.26 to 5.7 ms. Light 184 / 156 without,
  174 / 149 with, 3.7 and 5.2 long frames a second: **no gain in the light view**; the 12 second runs above said otherwise, and one run there differs from the next by 10 %.
- SPU work a frame at the smoky spot 49.3 to 41.7 worker-ms, the ray casts 14.0 to 6.8.
- SPURS suite off and on: 0 failed (it does not run this program). Pictures of both views: the same. On in the versions the user played from 2026-12-23 to 31; not looked at by itself.

## History and pitfalls

- 2026-12-23: built, run, merged into `work`.
- A check mode must not learn from the rays it only casts to compare, or every answer is one frame old and old ones are never tested.
- `min`, `max`, `far` and `near` are macros of the Windows headers.
- 2026-12-31: **off by default.** The user: "Is it even necessary with the SPU re-writes? It looks like it's technically cheaper to turn it off now." In an explosion on the PC the ray jobs take 1.58 ms a frame without it, 1.87 with it ([data](../../docs/data/cheaper-work-2026-12-31.txt), 1); on the Deck's way to the bridge no difference. The sounds' rays (`KZ_SOUND_RAYS`) and [[ray-split]] are switches of their own and stay on. On the Deck in the explosion 5.41 ms without it, 6.56 with it (4d; one pair, to be confirmed).
