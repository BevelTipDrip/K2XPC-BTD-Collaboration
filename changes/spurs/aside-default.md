---
id: aside-default
title: "KZ_ASIDE=1 (upstream's switch): only the particles' ray casts go to the task workers, skinning and vertices stay with the jobs"
digest: "Upstream's switch, another default. Made for the time when post effects ran on the SPUs. Costs 3 % of the average on 8 cores; on 6 cores the average gains 15 %."
chapter: waits
plain: "Upstream kept skinning away from the post effects by putting it beside the particles' ray casts, which the main thread waits for. The post effects are on the GPU now, so skinning can move back."
gain: "frame-to-frame change 3.55 → 2.16 ms; on six cores 1 % low 77 → 91 fps"
area: spurs
status: active
default: on
origin: upstream's own switch; ours is only the measurement and a branch that changes its default
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/spurs.cpp
symbols:
  - task_workers
settings:
  - KZ_ASIDE
tests: []
docs:
  - data/aside-2026-12-23.txt
  - data/upstream-first-2026-12-24.txt
issues:
  - "[[upstream-contributions]]"
depends_on: []
related:
  - "[[ray-split]]"
  - "[[physics-first]]"
checked: 2026-12-26
---
## What it does

K2XPC has two groups of six SPU workers: one for the engine's job lists, one for its tasks. Upstream sends two job lists to the task workers (`KZ_ASIDE=2`, its default): the particles' ray casts (jm_havok) and skinning, particle vertices and light
probes (jm_gfx), so that they do not compete with the post effects. The post effects run on the GPU now. With `KZ_ASIDE=1` only the ray casts go aside, and nothing stands in their way there: the main thread waits for them.

## Invariants

- With the effects on the SPUs (`KZ_POST_GPU=0`) the old default is right. Below 12 logical processors there are no task workers, and it changes nothing.

## Interactions

- [[ray-split]] lets idle workers of either group help with the rays that are left.

## Evidence

On plain upstream 1.0.9, eight runs in turns, 35 s a view ([data](../../docs/data/upstream-first-2026-12-24.txt)). Towards the smoke: frame to frame p99 3.55 to 2.16 ms, 1 % low 103 to 111 fps, 0.1 % 90 to 103, average 147 to 143. Limited to six
cores: average 106 to 122, 1 % low 77 to 91. The first run that showed it: [data](../../docs/data/aside-2026-12-23.txt).

## History and pitfalls

- 2026-12-23: the first change that made a difference to the swings. Branch `to-upstream/aside-default` makes it the default while the effects are on the GPU; nothing sent.
