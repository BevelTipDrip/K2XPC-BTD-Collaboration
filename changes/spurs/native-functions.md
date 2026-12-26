---
id: native-functions
title: "native.h: write a function of an SPU program in C++, and check it against the original in the game"
digest: "It gets the program's registers and local store; false: the original runs. Name it in spurecomp.py's REPLACED, then build the game code anew."
chapter: native
plain: "A small framework: write a function of an SPU program in C++, and let the game run it beside the original and compare the results."
gain: "what the next ones are built with"
area: spurs
status: active
default: on
origin: ours
upstream: no
files:
  - runtime/src/native.h
  - runtime/src/native.cpp
  - tools/spurecomp/spurecomp.py
symbols:
  - native::Add
  - native::Call
  - spu_replaced
  - REPLACED
settings:
  - KZ_NATIVE_CHECK
tests: []
docs: []
issues:
  - spu-work-on-the-gpu
depends_on: []
related:
  - particle-vertex
  - visible-native
  - light-probes
  - skin-native
checked: 2026-12-25
---
## What it does

Why there are copies at all: an SPU program can only address its own 256 KB. The addresses in its code are 18 bits long, so data has to be brought in and sent out (3.4 ms of worker time a frame at the second level, 11 % of the
SPU work, [[list-transfers]]). The translated code keeps those addresses, and it also counts on nobody changing its copy. A function written in C++ has neither limit: it can read the game's memory where it is.

**To write one:**

1. Name it in `REPLACED` of `tools/spurecomp/spurecomp.py`: (program, address). The translated function then asks the runtime first. Generate and build the game code once.
2. Write `bool f(native::Call& a)`: `a.word(r)`, `a.vec(r)`, `a.at(address)`, `a.quad`, `a.store`, `a.put(from, ea, size, tag)`. Return false for what it does not handle: the original does that call.
3. Register it: `static const native::Add mine({ "wws05", 0x4C98, "KZ_LIGHT_PROBES", "light picture", f, results });`, with the switch that turns it on. `results` names what the function leaves behind: EXACT, BYTES (off by at most `near`)
   or FLOATS (relative).
4. `KZ_NATIVE_CHECK=n`: every n-th call runs twice from the same state, the new function first, then the original, whose result is kept. The log says how many are near and how many wrong, both times, and once **where else the original
   writes**: scratch memory, which has to be looked at (does anybody read it later?).

## Invariants

- `c.r[0]` is given back: the translated caller returns to the address in it.
- A program is recognised by its name and address: right only while it sits at its link base, as all do here.
- The check compares what is declared, and what is sent to memory with `a.put`. A function that changes the game's memory in place (atomics) needs a check of its own ([[visible-native]]).

## Interactions

- [[skin-native]] replaces a whole job and does not use this.

## Evidence

Level two, 2026-12-25 ([data](../../docs/data/particles-half-2026-12-25.txt)): the three functions there compared in one run, 2.1 million calls, none wrong. Suites passed: renderer, pad, text, SPURS (7.67 M checks).

| Function | Original | In C++ |
|---|---|---|
| a vertex of a particle | 0.22 us | 0.02 us |
| light on an object, coefficients | 4.2 us | 1.0 us |
| light on an object, picture | 3.9 us | 0.9 us |

## History and pitfalls

- 2026-12-25: made from what [[visible-native]] and [[particle-vertex]] had each done on their own; both moved onto it. The latter's own check (KZ_PARTICLE_VERTEX_CHECK) went.
- Nothing in it is about Killzone 2: any program that `spurecomp.py` translates can use it. What is needed anew for each function is reading its assembly.
- Two functions that take 74 % of the ray casts are Havok's and branch at every byte ([[particle-rays]]): little to win there.
