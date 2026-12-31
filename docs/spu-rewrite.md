# Writing an SPU program anew

The aim (the user, 2026-12-28): all of them, "it's "death by 1000 cuts", it all adds up". Work item: [spu-work-on-the-gpu](../issues/spu-work-on-the-gpu.md). This page is for whoever takes one program, also a sub-agent.

## Try and check without the game

`py -3.14 kb/tools/k2xtapes.py play wws23 --set KZ_SKIN=1 --near 0.00001` plays 120 real jobs of the program, first as translated, then with what is switched on: does each leave the same in memory, and how long does it take. Seconds, no game, no launch
to ask for. Several can work at once, each in a checkout of its own (`git worktree`, `K2X_CODE`), as they share nothing but the tape. Times only compare within one call, and only while nothing else keeps the PC busy.

| Column | |
|---|---|
| entry | where in the program the job begins, from where the program lies |
| same again | the translated program made every step as on the tape |
| moved | jobs during which others changed what it read (lists of the job manager). Those lines are not compared, the rest is |
| memory right | all that the job wrote is the same (`--near`: numbers may be off by so much of themselves), and nothing else was written |
| us, least / first | the best of twelve runs / the first one, with its data not yet in the cache. **On the Deck the first is the truer one** |

"asks for .., which is not on the tape": the job manager went on to another job than it did then, or the new program reads something that the old one did not. Compare with the line of the translated program: what is not right there cannot be
right with yours.

## What makes it fast, by what was measured

- **Copying is the enemy.** A translated program copies its input into the local store and its output back. The Deck has 4 MB of cache for all; its main thread runs at 0.56 instructions a clock because it waits for data
  ([data](data/main-thread-code-2026-12-28.txt)), and the workers' copies push its data out. A new program reads and writes the game's memory where it lies.
- Whole programs, not single functions: the way in and out of a function costs, too. [[skin-native]] is the example: the job's own program still asks for its room and reports; all between is ours.
- AVX2 (`x86-64-v3`), as on the Deck. Big-endian memory: turn whole vectors, not single numbers.

## How a native job looks

`runtime/src/native.h`, "A whole job, done natively": `bool f(native::Job& j)` and one line that names program, entry, switch. It reads the game's memory where it lies (`j.in(ea)`), writes there (`j.out(ea, size)`, then `j.wrote(ea, size)`), and
asks the job manager for what the program asks it (`j.manager(slot, {..})`). A kind of job it does not know: return false **before anything is written or asked**, and the translated program does it. So one can begin with the most common kind.

**Small jobs that come in numbers:** the way from one to the next through the job manager costs more than they do (Deck: some 10 us). `j.next(wanted, what)` takes the next one off the list, if it is one of the same kind ([skin-groups](../changes/spurs/skin-groups.md)); where
a program of ours makes the jobs, let it put several into one ([particle-groups](../changes/spurs/particle-groups.md)). A job must never wait for something that another job in the list is to make.

`j.context` is the job's context in the local store as the job manager laid it out. What it has already loaded for the job (parameters, small inputs) is there too: use it from there; where the large inputs come from in memory stands in the job's
descriptor or its DMA lists.

## Tasks, and lines that others change (2026-12-28, evening)

- The tape `tasks` has 40 runs each of elf06, 07, 08, 09, 11, 13 (draw lists and what goes before them). Natively: like a job, with the entry of the ELF; no job manager, arguments in $3 and at LS 2780.
- What others wrote while the job ran is written again when the job looks there. Read such a line with `j.look` (a consistent copy) or `j.get(ea, size)` (where it lies), once for each GET and in the program's order, never with `j.in`; change it with `line_update`.
- `tools/spu/sym.py`: the exact formula of each result of a function, in the program's order. `tools/spu/tapes-mutants.patch`: taped jobs with changed data, for what the tape does not show. Both made for wws24.
- **Tapes show common cases only.** Changed jobs, with the translated program as the measure, found three mistakes in the sound that 120 right jobs had hidden. What goes back through the job manager is not on the tape; the player compares it.
- The translated program takes an estimate from a table for a whole vector if any lane is out of range: lanes that nobody uses can change the last bit.
- Bytes that a program never sets hold what was there before; a new program differs there and does no harm. Say which.
- Several agents at once: each a checkout and a scratch folder of its own; files with common names (`b.sh`, `T.py`) have been written over.

Done so far: [animation-native](../changes/spurs/animation-native.md), [reverb-native](../changes/spurs/reverb-native.md), [synth-native](../changes/spurs/synth-native.md), [particle-update](../changes/spurs/particle-update.md). Being written: [geometry-native](../changes/spurs/geometry-native.md), wws03 (feeder-native).

## Order of work

1. What goes in and out: `play` the program alone (KB in, KB out), read it in `generated/spu/<program>*.cpp`, and note the formats on a card before writing code.
2. The program written anew beside the old one, behind a switch of its own, off.
3. `play` until memory is right for all jobs that can be compared. Exact where it can be; where not, say how far off and why that does no harm.
4. Then in the game: `k2xauto.py`, the suites, the user's eye.

**Never into git, the kb or an upload:** tapes, `generated/`, anything of the game. Formats described in our own words are fine.

## Rules for a sub-agent

- Work only in the checkout you were given; read whatever else you need. Commit on its branch; never push. No pull requests, issues, comments, nothing on GitHub.
- **Never start the game**: no `k2xauto.py`, no `K2XPC.exe` or `kz2.exe` but through `k2xtapes.py play`. No `ssh`: the Deck is the user's.
- `. ./env.sh; ninja -j 5 -C build/svc kz2`: others work beside you. No `git stash`.
- The kb's hooks decline the first edit of some files and show notes: read them, then repeat the identical command. Leave the kb itself alone; report what belongs into it.
- Nothing of the game in a commit or a report: no code, no data, no long pieces of the translation. A format in your own words is fine.
- Every switch off unless set. Compact code in the style of the file beside it, comments that say why.
- Say what was measured and what is only likely. "Right" is what `play` says, not what the code looks like.
