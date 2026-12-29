# Tools for writing SPU programs anew

Made by sub-agents while they did it (2026-12-28), kept as they were: to start from, not finished. Paths: `<workspace>`, `<scratch>`. How it is done: [spu-rewrite](../../docs/spu-rewrite.md). None of them holds data of the game, but what
they put out does: never into git.

| | |
|---|---|
| `sym.py` | symbolic executor: the exact formula of each result of a translated function, in the program's order (wws24) |
| `tapes-mutants.patch` | taped animation jobs with random poses, times, weights: both programs on each, for the player of the tapes |
| `fuzz/` | the same for the sound (elf19, elf20): `fuzz.py` puts `mutate.inc` into a checkout's `job_tapes.cpp` (do not commit that). The translated program is the measure. It found three mistakes that 120 right jobs had hidden |
| `spui/` | an interpreter for SPU code that plays tapes (counts, traces), with a disassembler and a small decompiler |
