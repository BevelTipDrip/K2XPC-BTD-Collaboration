---
id: game-arch
title: "KZ_GAME_ARCH=v4: the game code built for processors with AVX-512"
digest: "Rejected, not in our line (feature/game-arch): no gain in frame times over 35 s a view. v4 game code needs AVX-512 to start, and is part of the stamp."
chapter: build
plain: "Build the game code for processors with AVX-512."
gain: "none in the frames, though some programs need up to 45 % fewer cycles: no frame waits for them"
area: launcher
status: rejected
default: off
origin: ours
upstream: no
files:
  - runtime/src/game_build.cpp
symbols:
  - for_avx512
  - stamp_of
settings:
  - KZ_GAME_ARCH
tests: []
docs: []
issues:
  - "[[spu-work-on-the-gpu]]"
depends_on: []
related:
  - "[[spu-numbers]]"
  - "[[game-stamp-pycache]]"
checked: 2027-01-02
---
## What it does

**Not in our line,** only on branch `feature/game-arch` (6fe6ffc). The launcher builds the game code on the player's own PC, for x86-64-v3 (AVX2, 16 vector registers). The SPU has 128 registers, and about a third of the instructions of some
translated programs move values to the stack and back. With `KZ_GAME_ARCH=v4` the compiler may use AVX-512, with 32 registers.

## Invariants

- Without the setting the stamp is the one of before: nobody has to build anew.

## Interactions

- Each change of the setting costs one build of the game code (68 s here), as the stamp differs.

## Evidence

- Outside the game: inflate 17 ms against 18 (seven runs each); SPURS suite 0 failed. Accesses to the stack in elf08 9,816 to 6,849, elf05 16,088 to 12,382; in wws02 and wws04 a little more.
- **Cycles a run (p50) of each program in the game** ([data](../../docs/data/game-arch-2026-12-23.txt), run arch-v3 against arch-v4, smoky and light): Havok elf01 -45 and -40 %, elf00 -46 % (smoky); skinning wws23 -15, -14; elf04 -10, -7;
  wws01 -7, -8; elf08 -2, -10; wws04 -1, -28 (rays differ in kind); wws02 -4, -2; **wws03, which every frame waits for, +8 and +3**.
- **Two pairs of runs** (the second in the other order), before the limiter. Light view: 1 % low 174 and 187 to 191 and 202 fps, 0.1 % low 153 and 163 to 165 and 167, frames 1 ms over the middle 6.8 and 3.3 a second to 2.5 and 1.2;
  the wait for Havok 0.55 and 0.63 to 0.33 and 0.47 ms. Smoky view: p50 5.68 and 5.82 to 5.64 and 5.52 ms, 1 % low 139 and 138 to 135 and 142, 0.1 % low 126 and 128 to 116 and 114 (two or three frames a run decide it).
- **Longer runs decide it, 22:01 to 22:24** ([data](../../docs/data/long-runs-2026-12-23.txt)): 40 s smoky, 1 % / 0.1 % low 138 / 124 against 137 / 124 fps; 35 s light, 174 / 149 against 173 / 154, frames 1 ms over the middle 5.2 against
  5.5 a second, the wait for Havok 0.93 against 1.01 ms. **No difference.** The gain above was what physics happened to do in 12 to 14 seconds. The fewer cycles a program needs are real; no frame waits for them.
- One run with it did not end within 170 s (the same run later took 123); why is not known.
- Not played by the user. Processors of Intel with AVX-512: not tried.

## History and pitfalls

- 2027-01-02: status set to rejected: it was built, run and not kept.
- 2026-12-23: built and run; `KZ_GAME_ARCH=auto` chooses by the processor, wws03 stays at v3. Meant to become the default (the user agreed), **not done, because the longer runs showed no gain**.
