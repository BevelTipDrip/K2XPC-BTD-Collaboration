---
name: native-diagnostics
description: K2XPC's own logging, trace and test switches (KZ_* environment variables, userdata/port_settings.txt) - how to find which exist and what each does, where they write, whether one is periodic or costs anything, and how to turn one on safely for a run. Use before enabling any diagnostic, before judging performance from a run, and when a log line needs explaining.
---

# Native diagnostics (K2XPC's own)

From MediEvil's skill (2026-11-15 to 12-12), rewritten for K2XPC on 2026-12-22.

## Find, don't remember

K2XPC has many switches (176 `KZ_` names in `runtime\` and `tools\` on 2026-12-22, a few of them CMake options).
Upstream documents them where they belong, not in one list. From the code checkout:

```
grep -rn '"KZ_TIMELINE"' runtime/src                   # where a switch is read, with the comment beside it
grep -rn -E 'KZ_[A-Z_]+' docs/*.md | grep -i <topic>     # upstream's tables and notes
grep -m1 '^#' tools/bench/*.py                           # what each upstream tool does (line 1)
py -3.14 kb/tools/kb.py find KZ_<NAME>   # our cards that add or use it
```

Tables: `docs\RENDERER.md` "Switches" (renderer, recordings, validation), `docs\PC_SETTINGS.md` (settings file,
`KZ_HEIGHT`, `KZ_FPS`, `KZ_PRESENT_LOG`), `docs\SPURS.md` (jobs: `KZ_JOBSTATS`, `KZ_TIMELINE`, `KZ_PROFILE_JOBS`,
`KZ_FRAMES`), `docs\INPUT.md`, `docs\SERVICES.md`, STATUS.md (each change names its switch, usually "`KZ_X=0`: as
before"). A card we write lists the switches it adds under `settings:`.

## Rules

- **A run with periodic log lines is not a run to judge performance by** (the user, MediEvil 2026-11-15: mouse
  diagnostics' lines made frame-time waves). Before a performance run, look for repeating lines in the last log:
  `sed -E 's/[0-9]+(\.[0-9]+)?/N/g' last_run.log | cut -c1-60 | sort | uniq -c | sort -rn | head`.
- **A switch that is off must cost nothing**: read it once into a constant (upstream does: `static const bool x =
  getenv(...)`), no clock reads, atomics or string building on hot paths while off. New diagnostics of ours keep rows
  in memory and write them at exit (MediEvil's model, 2026-12-12), not periodic reports.
- Set switches in the environment of the run (`tools/bench/*.py NAME KZ_X=1`, or the Play script); edit
  `userdata/port_settings.txt` only with a backup (`cp -p`), keeping its line endings, and re-read it before each
  launch: the game's menus write it too.
- Some switches exist only for tests and change behaviour (`KZ_NO_WINDOW`, `KZ_FAST_START`, `KZ_MUTE`, `KZ_GPU=null`):
  name them with every result.

## The ones upstream uses most for measuring

| Switch | What it gives | Where / reader |
|---|---|---|
| `KZ_FRAMES=file` | every flip's time, ns of QPC, 8 bytes each | the file; `sands.py` |
| `KZ_TRANSFERS=file` (ours, card frame-transfers) | one row per frame: every transfer between host memory and the GPU by kind, waits for the GPU and for pixel counts, `pre_waits` barriers, GPU and `draw()` time | CSV written at the end; `kb/tools/k2xframes.py` |
| `KZ_PRESENT_LOG=1` | QPC of each refresh, flip and present | log; `tools/bench/pace.py` (with `KZ_DISPLAY_SYNC=1`) |
| `KZ_TIMELINE=flip` (STATUS.md also uses a flip number or a path), `KZ_TIMELINE_FRAMES=n` | queue waits, GPU batches, SPU jobs, main-thread waits for a few frames | log; `tl.py`, `chart.py`, `stages.py`, `seq.py` |
| `KZ_SAMPLE=FROM,SECONDS[,FILE]` | in-process CPU sampler | file; `prof.py`, `lines.py`, `hotasm.py`, `mix.py` |
| `KZ_GPU_PROFILE=seconds` | samples the queue thread | log |
| `KZ_LATENCY=1`, `KZ_CAM_LOG=1` | input to picture, camera per frame | log; `latency.py`, `latread.py`, `aimview.py` |
| `KZ_LOG_TIME=1` | milliseconds since the start before each log line | log |
| `KZ_STACKS=seconds` | guest call stacks of every thread after that time | log (hang-crash-capture skill) |
| `KZ_VALIDATE=1` | Vulkan validation with synchronisation checks | log; slow |
| `KZ_BUGS=dir` | F9: a picture and a two-frame recording | dir (game data: never in git) |

Whether each is periodic or costs anything while on: read its code first; this table says what it is, not what it
costs.

## Logs

`last_run.log` beside the Play script (the development build's stderr); the package's K2XPC.exe writes its log to a
file of its own (CMakeLists.txt, `K2XPC_PACKAGE`) [where: not checked]. A failure ends with `FATAL ...`.
