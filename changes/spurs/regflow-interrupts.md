---
id: regflow-interrupts
title: "spurecomp: an SPU's switching of interrupts stores the registers only when a handler really runs"
digest: "bid/bie to a known place: off stores nothing, on only in the branch for a pending interrupt. Nobody may read registers but arguments from the context."
chapter: port
plain: "The engine's SPU programs switch interrupts off and on around each transfer. Every time, up to 120 registers were stored for a handler that hardly ever runs."
gain: "the particles' update 13 to 16 % less time, their feeder 31 %; all SPU work 3 % less standing, 6 % in motion; six cores 1 % low some 4 fps higher"
area: spurs
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/155)
files:
  - tools/spurecomp/spurecomp.py
symbols: []
settings: []
tests: []
docs:
  - data/physics-native-2026-12-26.txt
issues:
  - "[[explosion-rays]]"
depends_on: []
related:
  - "[[regflow-tail-calls]]"
checked: 2026-12-26
---
## What it does

`bi` with the D or E bit switches interrupts off or on and jumps, here nearly always to the next instruction: a critical section round a transfer. `emit_flow` (programs with [[regflow-tail-calls]]'s analysis) stored all registers newer than the
context at each. Only `spu_interrupts_enabled` needs them, so they are stored inside the branch that calls it; switching off stores nothing. `emit_function`, the scheme without the analysis, had always done it so.

## Invariants

- When interrupts come on and one is pending, everything newer than the context is stored: the handler runs, and the function goes on from the context.
- The runtime reads arguments (up to $31) from the context at calls, nothing else. What reads another register there would now see an old value (looked through 2026-12-26: nobody does).
- After any change here: a build with `--poison`, and play it.

## Interactions

- 30 programs come out differently: all jobs of the engine (wws), elf07, 08, 21, 22.
- The seven returns that switch interrupts store as before.

## Evidence

[Data](../../docs/data/physics-native-2026-12-26.txt), I.

- **Second level, eight cores, two runs against two:** wws02 3.10 to 2.72 worker-ms a frame standing, 2.46 to 2.06 swinging; wws03 0.79 to 0.55; all SPU work 20.6 to 20.0 and 14.6 to 13.7.
- **Six cores:** 1 % low, mean of two, 160 to 164 standing, 167 to 171 swinging, 154 to 163 shooting; change from frame to frame 5 to 15 % smaller. Small, but the same way in all three.
- Explosion: wws02 2,100 to 1,785 worker-ms. The lows there differ from run to run by more.
- In `work` (439a0cb) and the play build since 2026-12-26, night. `--poison`: 34,200 frames without a complaint. The four suites pass (SPURS: 8,635,978 checks).

## History and pitfalls

- 2026-12-26: found by listing the places where registers go in or out, by samples: "bi $2" with 120 registers, again and again.
