---
name: frame-jitter-capture
description: Find where single slow frames, spikes, streaks or uneven frame times come from in K2XPC on Windows - K2XPC's own frame data (KZ_FRAMES, KZ_PRESENT_LOG, KZ_TIMELINE, KZ_SAMPLE), a light WPR capture and PresentMon from hotkeys (kb/tools/capture), and the ETW analysis tools (kb/tools/etw). Use for any frame pacing, 1 % / 0.1 % low, stutter or spike investigation.
---

# Frame jitter capture and analysis

Goal: for each slow frame, what every thread did in it (ran, waited on whom, was starved, was interrupted). Data, not
toggles. From MediEvil's skill (2026-11-15 to 12-12), rewritten for K2XPC on 2026-12-22. Run on K2XPC on 2026-12-27 by the user
(PresentMon and two WPR traces: kb `docs/data/cap-fight-2026-12-27.txt`).
Tools: `<workspace>\kb\tools\capture\` and `...\tools\etw\` (kb `docs/study-medievil-tools.md`).

## Rules that cost MediEvil hours

- **Never WPR's built-in `CPU` profile for jitter.** It walks the stack on every context switch: 10.5 % of MediEvil's
  CPU at 237 FPS, and the jitter it showed went flat when the recording stopped. Use
  `tools\capture\wpr-jitter.wprp!Jitter` (switches without stacks, 1 kHz sampled stacks, DPC / ISR). Even that adds a
  few spikes: compare against a profiler-free stretch.
- **Profiler-free stretch first**, in the same session: ~60 s with nothing recording. That is the truth the capture is
  judged against.
- The ring keeps only the last ~75-90 s (MediEvil's event rate; K2XPC's not measured). During a `-stop` (~20-25 s)
  samples go on without switches or stacks.
- **Every capture has its own name; nothing is ever overwritten** (`<tag>-<yyyyMMdd-HHmmss>.etl`, `wpr-common.ps1`).
- Hotkeys **F10 for WPR: always start the scripts with `-WprKey F10`** (`wpr-session.ps1`: `-Key F10`), and F6 (PresentMon). The scripts' own default for WPR is F8, and F8 in the game saves K2XPC's recording of the last minute.
  Never F9 (K2XPC's bug report) or F11 (window / fullscreen).
- Alt-tab makes large spikes: tab back and wait ~1 min. No heavy work while the game runs.
- Exports are ~60 MB a second: put them beside the captures (`<captures>\wpr\exports`), never the scratchpad; delete
  them when done. `<captures>` is `K2X_CAPTURES`, else `<workspace>\captures`.

## K2XPC's own frame data first

**Ours** (kb `tools/`, each explains itself at its top): `KZ_PACE_LOG` with `k2xscreen.py` and `k2xcap.py` (calls and refreshes), `KZ_WAITS` with `k2xjobs.py`, `k2xchain.py`, `k2xpath.py` (who waits for whom), `k2xe2e.py` (hand to screen);
on the Steam Deck `tools/linux/deck/read/shown.py` and `misswhen.py`. Upstream's own:

Upstream answered most of its pacing questions with these (STATUS.md, `docs\SPURS.md`); each has a cost of its own, so
read its code before trusting a low measured with it:

| Switch | What | Reader |
|---|---|---|
| `KZ_FRAMES=file` | every flip's time, 8 bytes, ns of QPC (`gpu/state.cpp`, `gcm_time_ns` in `gcm.cpp`); `sands.py` writes `build/runs/NAME/frames.ft` | `sands.py` prints them |
| `KZ_PRESENT_LOG=1` | `refresh`, `lat flip`, `present` log lines with QPC ticks (`display_sync.cpp`, `gcm.cpp`, `gpu/vk.cpp`) | `tools/bench/pace.py RUN` (with `KZ_DISPLAY_SYNC=1`) |
| `KZ_TIMELINE=flip`, `KZ_TIMELINE_FRAMES=n` | per frame: queue waits, GPU batches, SPU jobs, the main thread's waits | `tools/bench/tl.py`, `chart.py`, `stages.py`, `seq.py`, `cyc.py` |
| `KZ_SAMPLE=FROM,SECONDS[,FILE]` | the in-process sampler (`runtime/src/sampler.cpp`) | `tools/bench/prof.py`, `lines.py`, `hotasm.py` |
| `KZ_JOBSTATS=1` | time per job module and frame (`spurs.cpp`) [whether it prints periodically: check first] | the log |

## Setup (the user's go for the launch; the user runs the scripts: WPR needs administrator rights)

1. K2XPC's frame times on: `KZ_FRAMES=<captures>\frames\<tag>-<date-time>.ft` (a new name each run; make the folder
   first: the runtime only opens the file, `gpu/state.cpp`).
2. The user runs `tools\capture\capture-session.ps1 -WprKey F10` (one administrator prompt, before the game): **F6** a PresentMon
   recording (QPC times, `-PmSeconds`, default 60), **F10** saves the WPR ring; `-Gpu` for JitterGpu, `-NoWpr` for
   PresentMon only, `-Process kz2.exe` for the development build. WPR alone: `wpr-session.ps1 -Key F10 [-Gpu]`.
3. Write down the time of each message of the user's as it arrives
   (`date +%H:%M:%S >> <scratchpad>/run-notes.txt`): their messages carry no times on our side.

## Lining things up [not built]

- `KZ_FRAMES` and PresentMon's `--qpc_time` both count QPC [inferred from the code and PresentMon's option]: their
  rows line up directly.
- ETW times are microseconds from the ETL's start. MediEvil mapped frames through its flip trace's wall-clock row;
  K2XPC needs the ETL's start as a QPC value [how xperf reports it: not checked]. Until then, choose export windows
  from `etw_export.py`'s span and the run notes, not frame by frame.

## Analysis (game closed)

```
cd kb/tools/etw    # from <workspace>
py -3.14 etw_export.py <etl>                                        # span (local start / end)
py -3.14 etw_export.py <etl> <from_s> <to_s> <out.csv>              # 2-5 s around the slow frames
py -3.14 etw_sysfn.py <out.csv> K2XPC.exe <from_s> <to_s>            # top functions and threads
py -3.14 etw_long_waits.py <out.csv> <tid> <from_s> <to_s> 0.8       # one thread's long waits and who woke it
py -3.14 etw_gaps.py <out.csv> <tid>=<name> ...                      # longest off-CPU stretches
py -3.14 etw_waits.py <out.csv> <tid>=<name> ...; etw_locks.py <out.csv> <pid>; etw_procs.py <out.csv>
```

`K2X_ETW_PROCESS=kz2.exe` for the development build. K2XPC names its threads ("gpu queue", "gpu recorder", "vertical
blank", "window and input", "gpu pipelines", "SPURS <ea>.<n>", guest threads by their own names); how the export shows
names: not checked. A run of ~1 ms waits "readied by Idle" is a timer-polling loop; the last waker is what it waited for.

## Pitfalls in the tooling

- Bash heredocs eat backslashes: write analysis scripts with the Write tool.
- An xperf export re-reads the whole ETL each time (~1 min per 3 GB): export a few short windows, not the run.
