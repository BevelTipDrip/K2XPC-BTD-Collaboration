# Tools for writing SPU programs anew

Made by sub-agents while they did it (2026-12-28), kept as they were: to start from, not finished. Paths: `<workspace>`, `<scratch>`. How it is done: [spu-rewrite](../../docs/spu-rewrite.md). None of them holds data of the game, but what
they put out does: never into git.

| | |
|---|---|
| `sym.py` | symbolic executor: the exact formula of each result of a translated function, in the program's order (wws24) |
| `tapes-mutants.patch` | taped animation jobs with random poses, times, weights: both programs on each, for the player of the tapes |
| `fuzz/` | the same for the sound (elf19, elf20): `fuzz.py` puts `mutate.inc` into a checkout's `job_tapes.cpp` (do not commit that). The translated program is the measure. It found three mistakes that 120 right jobs had hidden |
| `fuzz-lists/` | recorded runs of the geometry lists (elf08) changed in 25 ways: `fuzz.py on` puts it into a checkout's `job_tapes.cpp`, `off` takes it out; `fz.sh ROUNDS` |
| `feeder/` | wws03: changed jobs (`fuzz.inc`, `fuzz.sh`), and `stress.inc`: two managers and three workers on the same lists, a million jobs, none may be lost or doubled |
| `groups/` | [particle-groups](../../changes/spurs/particle-groups.md): the manager and the update with sixteen systems in a job against one job each (`groups.sh TIMES`, 10 s): the same parts, the same memory |
| `neighbours/` | [skin-groups](../../changes/spurs/skin-groups.md): six workers, a job manager and a main thread on one list, each job once; skinning jobs in one run against one after another (`neighbours.sh ROUNDS`, 15 s) |
| `vertices/` | wws01: changed jobs (`go.sh TIMES SEED`), eight threads on one job (`st.sh`), time by kind (`kinds_time.py`) |
| `soundcheck.py` | compares recordings of the game's sound: loudness, bands, clicks, gaps |
| `spui/` | an interpreter for SPU code that plays tapes (counts, traces), with a disassembler and a small decompiler |
| `mix/` | wws27 (2026-12-31): `flat.py`, `emit.py`: straight SPU code to formulas to AVX2; `mutate27.inc`, `fuzz27.py`: changed jobs; `spui.cpp`: snapshots, counts by module |
| `mp3/` | elf21 and elf22 (2026-12-31): changed frames in chains (`on.py` puts `fuzz.inc` into a checkout's `job_tapes.cpp`; do not commit that) |
| `lights/` | elf09 and elf11 (2026-12-31): `ssa.py`, `all.py`: a decompiler for whole SPU functions; changed runs (`fuzz9.*`, `fuzz11.inc`, `mkf.sh`, `fz.sh`) and which code they reach (`cov.sh`) |
| `reverb/` | elf20 (2026-12-31): chains (`on.py` puts `chain.inc` into the `job_tapes.cpp` of the checkout named by `CODE`; do not commit that; `c.sh`): the result of each job goes into the next, translated and native side by side; `tape.py` reads tapes in Python |
| `ssa.py` | the decompiler of `lights/`, set up for elf20; its first pass no longer hangs on large functions |
| `updates/` | [particle-update](../../changes/spurs/particle-update.md) (2026-12-31): changed jobs (`mut02.inc`, `many.sh`), eight workers on the same lists (`storm2.inc`, `storm.sh`), an update with its vertices in one job against the two translated ones (`verts.inc`, `verts.sh`), several in one job (`groups.inc`, takes the place of the one in `groups/`, which hung on these tapes). The `.inc` go into a checkout's `job_tapes.cpp`; do not commit that |
| `visibility/hiders/` | the same for the level's hiders (2027-01-01): changed runs with pieces moved, turned, put before openings (`addfuzz.py`, `mkfuzz.py`), deliberate mistakes (`wrong.py`), by turns with an old build (`ab.py`) |
