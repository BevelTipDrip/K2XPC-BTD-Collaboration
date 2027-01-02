---
id: list-transfers
title: "Transfers of the draw-list programs without the long way (KZ_LIST_TRANSFERS=0: as before)"
digest: "Does nothing since particles-before is off (f495187): only its programs come this way. A transfer must still do add_kept, show_kept, stamp for 64 bytes."
chapter: native
plain: "A shorter way for the memory transfers of the programs that write the draw lists."
gain: "3 % of the geometry program when it was built; nothing since particles-before is off"
area: spurs
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/spu.cpp
  - runtime/src/before.h
  - runtime/src/before.cpp
symbols:
  - list_transfer
  - spu_mfc_command
  - any
  - dirty
settings:
  - KZ_LIST_TRANSFERS
tests: []
docs:
  - data/work-1.1.0-2026-12-25.txt
issues:
  - "[[gpu-starved]]"
depends_on: []
related:
  - "[[particles-before]]"
  - "[[list-halves]]"
checked: 2027-01-02
---
## What it does

With [[particles-before]] on, the programs that make the draw lists get no `c.mem`, so that every transfer comes to the runtime, where it went through the command switch, `execute`, `transfer` and `transfer_now`. `list_transfer` does the
plain ones at once (whole quadwords, no list, no recorder, not the labels). `before::any` asks `dirty` first: 1 KB for all scene memory, where the bits themselves are 500 KB.

## Invariants

- The order in `any`: the data is read first, then `dirty`, then the bits. A keeper sets `dirty` before the bit, and the bit before the new data is written.
- Same effect as `transfer()`: after a write `lines_written` and `add_kept`, after a read `show_kept`, and `stamp` for 64 bytes read by elf13.
- Left to the long way while the memory recorder, a DMA hook or a stalled list is there.

## Interactions

- The draw-list programs are native as a whole now ([[geometry-native]], [[forward-native]], [[shadows-native]], [[visibility-native]]) and make no transfers; only what they hand back would come here.
- **Does something only with [[particles-before]] on, which is off since 2027-01-01** (`BeforeRun` in spurs.cpp): without it `spu_transfer` in the game code has a short way of its own.
- [[visible-native]] reads its records and meshes by itself and needs few transfers.

## Evidence

[Data](../../docs/data/work-1.1.0-2026-12-25.txt). Three parts of elf08: 5.87 to 5.69 ms a frame together (still), 3.84 to 3.80 (swinging). Frames as before. Samples had shown 21 % of elf08 in the runtime; the most of that is waiting for memory.

## History and pitfalls

- **2026-12-25, all transfers timed** ([data](../../docs/data/transfers-2026-12-25.txt)), as the user asked why they are expensive: they are not, each is 20 to 100 ns; there are 83,700 a frame (38.5 MB), 11 % of all SPU work. No single fault
  in it is worth more than 1 %. The short way for the particle programs and setting `dirty` only once gained nothing and were taken out. A program done natively has none.

- 2026-12-25: meant as the first step on elf08's runtime share. The next would have to fetch the data earlier (prefetch), not call less.
