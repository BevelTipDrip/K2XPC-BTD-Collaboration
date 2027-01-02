---
id: native-functions
title: "native.h: write a function of an SPU program in C++, and check it against the original in the game"
digest: "Program's registers and local store; false: the original runs. On 1.1.1 a jump at load, no new game code; not for functions the compiler builds into callers."
chapter: native
plain: "A small framework: write a function of an SPU program in C++, and let the game run it beside the original and compare the results."
gain: "what the next ones are built with"
area: spurs
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/native.h
  - runtime/src/native.cpp
symbols:
  - native::Add
  - native::AddJob
  - native::Job
  - native::Call
  - native::install
settings:
  - KZ_NATIVE_CHECK
tests: []
docs: []
issues:
  - spu-work-on-the-gpu
depends_on: []
related:
  - "[[job-tapes]]"
  - "[[loads-used]]"
  - particle-vertex
  - visible-native
  - light-probes
  - skin-native
checked: 2026-12-27
---
## What it does

Why there are copies at all: an SPU program can only address its own 256 KB. The addresses in its code are 18 bits long, so data has to be brought in and sent out (3.4 ms of worker time a frame at the second level, 11 % of the
SPU work, [[list-transfers]]). The translated code keeps those addresses, and it also counts on nobody changing its copy. A function written in C++ has neither limit: it can read the game's memory where it is.

**To write one:**

1. Find the program and the address. That is all: when the game code is loaded, the first bytes of the translated function become a jump (upstream's `replace.h`), so **no new build of the game code**.
2. Write `bool f(native::Call& a)`: `a.word(r)`, `a.vec(r)`, `a.at(address)`, `a.quad`, `a.store`, `a.put(from, ea, size, tag)`. Return false for what it does not handle: the original does that call.
3. Register it: `static const native::Add mine({ "wws05", 0x4C98, "KZ_LIGHT_PROBES", "light picture", f, results });`, with the switch that turns it on. `results` names what the function leaves behind: EXACT, BYTES (off by at most `near`)
   or FLOATS (relative).
4. `KZ_NATIVE_CHECK=n`: every n-th call runs twice from the same state, the new function first, then the original, whose result is kept. The log says how many are near and how many wrong, both times, and once **where else the original
   writes**: scratch memory, which has to be looked at (does anybody read it later?).

**A whole job** (branch `feature/job-tapes`, 2026-12-28): `bool f(native::Job& j)` and `native::AddJob`. No local store needed: `j.input(address, size)` finds an input where it lies in memory, `j.in`/`j.out`/`j.wrote` read and write the
game's memory, `j.manager(slot, {..})` asks the job manager. For a program that is taken this way, the job manager's orders to load are only noted down ([[loads-used]]). Checked with [[job-tapes]]; how to:
[spu-rewrite](../../docs/spu-rewrite.md).

## Invariants

- **A whole job returns false only before it has written or asked anything**: the translated program then does it from the start, and its inputs are brought first.
- `c.r[0]` is given back: the translated caller returns to the address in it.
- A program is recognised by its name and address: right only while it sits at its link base, as all do here.
- With the jump: the compiler must not have built the function into a caller, or that call never comes here. `clang-cl .. -clang:-Rpass=inline` on its file in `generated/spu` tells (without `-w`, which silences it). None of our
  twelve is; very small ones are (`f_141a8` of elf04, seven times).
- Ours are put in place before upstream's own: where both have the same function, the one switched on here runs. `KZ_NATIVE=<names>` chooses among upstream's.
- An input may still lie in main memory (`t.later`, upstream's "loads" in spu.cpp): for wws05 ([[light-probes]]) and for whole jobs. A function that reads such a one looks there, and calls `spu_settle` before it hands back.
- The check compares what is declared, and what is sent to memory with `a.put`. A function that changes the game's memory in place (atomics) needs a check of its own ([[visible-native]]).

## Interactions

- `KZ_NATIVE_CHECK` is read twice: here as a number, and by upstream's own native functions (`spu_native.cpp`, with `KZ_NATIVE=check`) as a list of names.
- [[skin-native]] replaces a whole job and does not use this.

## Evidence

Level two, 2026-12-25 ([data](../../docs/data/particles-half-2026-12-25.txt)): the three functions there compared in one run, 2.1 million calls, none wrong. Suites passed: renderer, pad, text, SPURS (7.67 M checks).

| Function | Original | In C++ |
|---|---|---|
| a vertex of a particle | 0.22 us | 0.02 us |
| light on an object, coefficients | 4.2 us | 1.0 us |
| light on an object, picture | 3.9 us | 0.9 us |

## History and pitfalls

- 2026-12-27: moved to upstream's way of getting in, and the question in the translated functions removed. First both at once: no call came past the jump in two runs of the second level.
- 2026-12-25: made from what [[visible-native]] and [[particle-vertex]] had each done on their own; both moved onto it. The latter's own check (KZ_PARTICLE_VERTEX_CHECK) went.
- Nothing in it is about Killzone 2: any program that `spurecomp.py` translates can use it. What is needed anew for each function is reading its assembly.
- Two functions that take 74 % of the ray casts are Havok's and branch at every byte ([[particle-rays]]): little to win there.
