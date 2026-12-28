# Writing an SPU program anew

The aim (the user, 2026-12-28): all of them, "it's "death by 1000 cuts", it all adds up". Work item: [spu-work-on-the-gpu](../issues/spu-work-on-the-gpu.md). This page is for whoever takes one program, also a sub-agent.

## Try and check without the game

`py -3.14 kb/tools/k2xtapes.py play wws23 --set KZ_SKIN=1 --near 0.00001` plays 120 real jobs of the program, first as translated, then with what is switched on: does each leave the same in memory, and how long does it take. Seconds, no game, no launch
to ask for. Several can work at once, each in a checkout of its own (`git worktree`, `K2X_CODE`), as they share nothing but the tape. Times only compare within one call, and only while nothing else keeps the PC busy.

| Column | |
|---|---|
| same again | the translated program made every step as on the tape |
| moved | others changed what the job read while it ran (mostly the job manager's lists): on a memory that stands still it would go another way, so it is not compared |
| memory right | all that the job wrote is the same (`--near`: numbers may be off by so much of themselves) |
| us, least / first | the best of twelve runs / the first one, with its data not yet in the cache. **On the Deck the first is the truer one** |

"asks for .., which is not on the tape": the job manager went on to another job than it did then. Not a fault of the program.

## What makes it fast, by what was measured

- **Copying is the enemy.** A translated program copies its input into the local store and its output back. The Deck has 4 MB of cache for all; its main thread runs at 0.56 instructions a clock because it waits for data
  ([data](data/main-thread-code-2026-12-28.txt)), and the workers' copies push its data out. A new program reads and writes the game's memory where it lies.
- Whole programs, not single functions: the way in and out of a function costs, too. [[skin-native]] is the example: the job's own program still asks for its room and reports; all between is ours.
- AVX2 (`x86-64-v3`), as on the Deck. Big-endian memory: turn whole vectors, not single numbers.

## Order of work

1. What goes in and out: `play` the program alone (KB in, KB out), read it in `generated/spu/<program>*.cpp`, and note the formats on a card before writing code.
2. The program written anew beside the old one, behind a switch of its own, off.
3. `play` until memory is right for all jobs that can be compared. Exact where it can be; where not, say how far off and why that does no harm.
4. Then in the game: `k2xauto.py`, the suites, the user's eye.

**Never into git, the kb or an upload:** tapes, `generated/`, anything of the game. Formats described in our own words are fine.
