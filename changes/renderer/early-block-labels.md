---
id: early-block-labels
title: "KZ_EARLY_BLOCKS: the label that gives a 256 KB block of frame memory back (E0010480) is stored when the queue reaches the next block, not behind pixel counts"
digest: "The main thread waits for this label: 1.4 to 2 ms a frame at the bridge on the Deck. Stored too soon, a draw can lose its program (opcode 35): one block behind."
chapter: renderer
plain: "Give frame memory back to the game a little sooner."
gain: "PC: the wait for a free block 1.17 → 0.13 ms a frame; Steam Deck: two pairs, 85 and 180 missed refreshes to 38 and 39, to be confirmed in turns within one run"
area: renderer
status: active
default: on
origin: ours
upstream: no
files:
  - runtime/src/gpu/state.cpp
symbols:
  - release
  - backend_report
  - stat_early_blocks
  - blocks_back
settings:
  - KZ_EARLY_BLOCKS
tests: []
docs:
  - study-medievil-performance.md
  - data/bridge-main-thread-2027-01-01.txt
issues:
  - "[[gpu-half-busy-uneven-frames]]"
  - "[[deck-battle]]"
depends_on: []
related:
  - "[[frame-transfers]]"
checked: 2027-01-02
---
## What it does

**On by itself with 2 since 17363b4 (2027-01-01):** the label is stored when the queue reaches the next one, one block behind (`early_blocks` in state.cpp). What follows describes 1, the experiment it came from: at once.

The engine builds each frame in 256 KB blocks and gets the old block back when the label E0010480 at the start of the
next one is stored (upstream's docs\STATUS.md, "opcode 35"). Upstream stores every label except the end of frame
(E00104B0, `early_label`) only after the pixel counts queued before it have come back from the GPU: in the first run
each of the 22 a frame was held ~1 ms (p50 0.96, p90 1.31). With `KZ_EARLY_BLOCKS=1`, `release` returns false for it
(the caller stores it at once), as the end of frame is, once `chores_settle` has copied everything read from the old
block. An experiment for the user's point that the CPU side "could easily be waiting on a write from the GPU".

## Invariants

- Only E0010480, and only if `releases` holds no older value of it (values never go backwards) and no copy barrier
  (`ea == 0`, labels waiting for surface copies to the guest); it may pass reports, which the engine waits for itself
  (`report_wait`).
- `program_blocks` still counts at `release` (before the check), so `fprog_get`'s kept copies work as before; with
  the blocks back sooner, the engine may refill one while a later block still draws with a program in it: the kept
  copy then serves ("given to something else ... the copy kept of it is used"), or the draw is left out.
- Counted: `stat_early_blocks`; `backend_report` prints it at exit with the kept-copy and left-out counts.
  Timeline event "early block".

## Interactions

- frame-transfers: the label holds show in the timeline (`k2xtimeline.py`, release -> "late label").
- Upstream's `early_label` (KZ_EARLY_LABEL) does the same for the end of a frame, gated to one frame ahead; this has
  no such gate: with 1 blocks come back as fast as the queue consumes them, as on the console, where the chip had read ahead.

## What MediEvil found (read 2027-01-01, asked for by the user)

The user: "look into MediEvils lock-free memory frees, as well as other memory related improvements, there was a lot of work done to prevent this exact type of stall." Its notes, and what each means here:

- **A label goes to the game once the data before it has been read and copied, not once the card is done.** That is its default. Tied to the card as a trial (its U5-2): the Deck 64.0 to 41.2 fps, dropped. Its card is done 15.6 ms after recording on the Deck, 0.44 on the PC; ours holds this label 14.8 and 6.2. So this one label is in the state it dropped.
- **Never before the copies** (its async fences: flicker and a broken heap), **and never further ahead than 2 frames** (its early frame label). Here: `chores_settle` before it, and the frame's own label keeps its limit (`frames_ahead`).
- **Memory the game winds back while the port still reads it** was its danger too: only labels where nothing is wound back go early. Here that is the program in the old block: one block behind.
- Cheap and lock-free frees (keep the access of freed pages, look addresses up without the lock, keep temporary blocks 127 frames): nothing to gain in play here. In 3,426 frames at the bridge the main thread made no call that frees or takes memory, and no thread waited for a page.
- The driver's memory calls away from the drawing thread: done for taking ([[memory-ahead]]; none in that recording). Frees wait until the card is done, on the thread that notices it.
- Locks under one global lock (11.8 % of its main thread): the game's light mutexes are already taken with one atomic operation here. Fences in the translated main code: 413 full ones (`sync`), the 135 light ones cost nothing already; how often the full ones run is not measured.

## Evidence

- **2027-01-01, from recordings of 31 December ([data](../../docs/data/bridge-main-thread-2027-01-01.txt)): the wait is on the main thread, not in SPU programs.** When the ring of blocks is full, sub_457B0 naps 30 us at a time until this label comes. On the Deck at the bridge 1.4 and 2.0 ms a frame, over 2 ms in 28 and 42 % of the frames, up to 10 ms; the label is held 14.8 ms, until the card is done. On the PC 1.0 ms a frame, held 6.2 ms (1 ms in December: since then we run further ahead). Not run with the switch on since.
- **`KZ_EARLY_BLOCKS=2`, built the same evening** (2002163, feature/blocks-sooner; **on by default since 17363b4**, after the second pair: the user, "Yes, you can do all of that"): the label is stored when the queue reaches the next one. By then every draw of the block that could use a program in the old one has been read, so the window of opcode 35 should be closed [inferred from upstream's description]. It can never come later than before: it waits in the same line as well.
- **Still open:** no test has such a label, and the long play that was asked for on 2026-12-26 is not recorded.
- The Deck's pairs say less than they seem to: later runs of one version with it on missed 38 to 140 (data, 9), so only the 180 lies outside.
- Measured (data, 4): PC 1.17 to 0.13 ms a frame, both runs at the cap. Deck, two pairs in opposite order: 85 and 180 missed refreshes to 38 and 39, 1 % low shown 45 and 43 to 53 and 53, the change from frame to frame 0.45 and 0.86 to 0.25 ms. No draw lost, no kept copy needed. Renderer tests 762 checks, none wrong (they have no such label).

- **2026-12-26** ([data](../../docs/data/one-by-one-2026-12-26.txt)): 1 % low standing 204 to 207 and 203 fps, moving 205 to 215 and 211, shooting 179 to 199 and 193 (two runs). On top of [[vertex-vram]] and without [[physics-first]] little is left of it: 221 to 222, 212 to 218, 201. Kept copies used: 0, draws left out: 0. Not in what we played then,
  as a program in a block given back too soon can cost a draw: first a long play test of the rest.

- Built 2026-12-22 on `feature/gpu-data-paths`; compiles. No test exercises it (the renderer scenes use no such
  label). Not run in the game at that time. What decides: lows, frame-to-frame change, the timeline's label holds and SPU job
  times, and the exit line's kept / left-out counts; any wrong shader for a frame is a failure.

## History and pitfalls

- 2026-12-22: written after the timeline of the first profiling run (22 block labels a frame, ~1 ms each behind pixel
  counts).
- 2026-12-22, **run** by the user (one launch, no visual fault reported): no gain (p99 11.50, p99.9 12.94 ms; base 11.64 / 13.08). Whether a label was ever stored early is not known: the count is not printed at a normal quit. Work item gpu-half-busy-uneven-frames.
- 2026-12-22 23:22 (wait-audit): SPU programs look at the label but none waits for it in the level: no gain to expect there.
