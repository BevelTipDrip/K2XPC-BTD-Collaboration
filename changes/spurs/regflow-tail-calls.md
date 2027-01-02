---
id: regflow-tail-calls
title: "spurecomp: a jump into a function from a table is a call and a return in one, so Havok's programs keep registers in host variables"
digest: "One unknown jump turns regflow.py off for a whole program. Only a jump whose block gives the frame back counts, proven for $0, $1. After any change: --poison."
chapter: port
plain: "The physics stored all 128 registers of an SPU at every call and read dozens back. The translator could avoid that already, but one kind of jump had switched it off."
gain: "elf01 21 % less time (265 → 210 ms in an explosion), the wait for a physics step 1.24 → 1.05 ms; six cores: nothing measurable on top"
area: spurs
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/155)
files:
  - tools/spurecomp/regflow.py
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
  - "[[collide-native]]"
  - "[[mesh-triangle]]"
  - "[[native-functions]]"
checked: 2026-12-26
---
## What it does

`regflow.py` works out for a whole program what each function reads, changes and gives back, so that a call only stores and reloads what matters. It was left out for a program with any computed jump to an unknown place: all 128 registers stored
at each call, up to 60 and more read back. 19 % of elf01's time.

elf00 has one such jump and elf01 three. All four are calls by jump: the function gives its frame back, loads its return address into $0 and goes on in a function from a table. The analysis takes that as a call of an unknown function (reads what
one may read, changes what one may change) and a return.

## Invariants

- **Only if proven:** at the jump $0 and $1 hold what they held at the function's entry, on every way, in every function the block is part of. One jump that is not, and the whole program stays with the old scheme.
- The block itself must give the frame back (`ai $1, $1, n` and `lqd $0`). A switch that was not recognised, in a function without a frame, would pass the proof and be wrong.
- At the jump $0 to $31 are stored if they are newer than the context, and whatever a caller may read after the return.
- After any change to regflow.py: a build with `--poison`, and play it (docs/SPU.md).

## Interactions

- After a call of an unknown function its arguments no longer count as unchanged in the context. That was so before for all programs [inferred: a gap in the logic, no fault seen]; no program comes out differently for it.
- The game code has to be built anew; no switch.

## Evidence

[Data](../../docs/data/physics-native-2026-12-26.txt), F and G.

- elf01 265 to 210 worker-ms in 2.8 s of an explosion, with [[collide-native]] and [[mesh-triangle]] together 335 to 210. The main thread's wait for a step 1.16 to 1.31, then 1.03 and 1.07 ms. The spikes in the present calls: no fewer.
- Six cores, four runs against five: no difference in the lows; the longest frame 7.5 to 8.7 against 8.2 to 9.3.
- `--poison`: two explosions and the second level without a complaint. The four suites pass (SPURS: 8,698,327 checks).

## History and pitfalls

- 2026-12-26: found by sorting the samples by what the SPU instruction does, not by function: "registers in or out" was the largest item.
- 43F0 and 15688 were next for a native version. A look at where inside they spend their time showed that it would gain little.
