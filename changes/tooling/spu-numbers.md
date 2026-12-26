---
id: spu-numbers
title: "KZ_SPU_NUMBERS: addresses and flags of translated SPU code as plain numbers beside the registers (rejected)"
digest: "Rejected: the compiler does it already. 17 % slower where sums became numbers too, no gain for loads alone. Time SPU code by the inflate test's MB in ms."
chapter: native
plain: "Let translated SPU code keep addresses and flags as plain numbers, not in vector registers."
gain: "none: the compiler does it by itself already, and one version was 17 % slower"
area: tooling
status: rejected
default: off
origin: ours
upstream: no
files:
  - tools/spurecomp/scalar.py
  - tools/spurecomp/spurecomp.py
  - runtime/include/kz/spu_ops.h
symbols:
  - twins
  - near
settings:
  - KZ_SPU_NUMBERS
tests: []
docs: []
issues:
  - "[[spu-work-on-the-gpu]]"
depends_on: []
related:
  - "[[game-arch]]"
checked: 2026-12-23
---
## What it does

Only on branch `feature/spu-numbers`. The SPU keeps an address in the first word of a 16-byte register, and reads a number by loading 16 bytes and rotating it to the front. The translator gave each register used
as an address, amount or flag a second variable with its first word, worked out from other such numbers (`=1`), or only where the number is read from memory (`=2`).

## Invariants

- The registers themselves were worked out as before; the compiler was to leave out what nobody needs.

## Interactions

- None in `work`.

## Evidence

- **Measured 2026-12-23**, the game's own inflate program (elf05) in `tests/spurs`, 8.7 MB, seven runs each in turns: as before 18 ms, `=2` 18, `=1` 21. SPURS suite with `=1`: 0 failed.
- In elf08, wws02, wws03, wws04 and elf13 `=1` took numbers out of vector registers 22 to 33 % less often and made the code 3 to 7 % longer; `=2` changed next to nothing.
- **How not to measure:** the whole inflate test by its processor time. It sleeps and hands over 55,000 tiny pieces; all versions came out within 3 %.

## History and pitfalls

- 2026-12-23: built, measured outside the game, rejected. Seen in wws04's code on the same day as "four instructions where one might do"; that was the translator's text, not what the compiler makes of it.
