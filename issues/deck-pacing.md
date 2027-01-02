---
id: deck-pacing
kind: issue
title: "The Steam Deck at 60: refreshes missed behind the game, its echo in ours, and the drops to 30 in explosions"
state: in progress
priority: high
opened: 2026-12-29
updated: 2027-01-02
cards:
  - "[[present-mode]]"
  - "[[present-thread]]"
  - "[[screen-rate]]"
  - "[[steady-clock]]"
issues:
  - "[[even-pace]]"
  - "[[explosion-rays]]"
docs:
  - steam-deck.md
  - data/deck-pacing-2026-12-28.txt
---
## Now (2027-01-02): the pictures are even when the frames are ready; two things are left here

- **What was ours is done** and on by itself in our releases: a frame left out instead of holding the game (`KZ_LEAVE_OUT`), the call tied to the refresh (`KZ_BEAT=3`), frames done in good time (`KZ_ARRIVE`), memory asked for ahead ([[memory-ahead]]),
  the screen found again after changes of its rate ([[screen-rate]]). In the second level at 90 Hz 0.2.0 missed 0, 5 and 0 refreshes ([data](../docs/data/release-0.2.0-2027-01-01.txt), 1).
- **Where refreshes are missed now the processor is late:** [[deck-battle]], [[giant-ticks]].
- **The user compares MAILBOX and FIFO** with the Deck's limit off ("To try", below). First word, 2027-01-01: "They seemed more or less the same, but it's hard to tell, I will have to do some more testing". No runs of ours there without their word.
- **Left with SteamOS:** some repeated pictures a minute while a done frame waits. Two leads are ruled out, one was found in the trace, 4 to 8 are open. SteamOS 3.9.8 mends lead 1, which is ruled out here; before that update
  a baseline all the same, as it changes gamescope, kernel and driver together.
- Never block the Deck's sleep: [[deck-black-after-tests]].

## Before (2026-12-29)

**The user:** "Those all seem like good leads, let's get a short summary of the research noted down in our queue so the potential leads don't get lost." The full report and its five parts lie on this PC only: `<workspace>/captures/research/`
("Steam Deck frame pacing"). Short form with links: [steam-deck](../docs/steam-deck.md); measurements: [data](../docs/data/deck-pacing-2026-12-28.txt).

One spike on the graph is three things:

| | What | Whose | State |
|---|---|---|---|
| 1 | The screen repeats a picture, some 8 times a minute, with two or three done frames waiting (104 in 739 s) | SteamOS: gamescope or the kernel | open, leads below |
| 2 | Some 65 ms later the game is held for a frame, as the queue is full: the larger spike | ours | `KZ_LEAVE_OUT=2`: 1 echo after 118 repeats in ten minutes, 17 ms less delay (test branch) |
| 3 | 4 to 28 frames in a row at 33 ms in explosions, the card done after 6 ms | ours | **no such run any more in the user's session of 2026-12-29, 12:24**; single frames are left. They wait for physics (`elf00`, `elf01`: 1.4 to 8.8 ms of work, without their own waiting) while the ray casts (`wws04`: 2.4 to 10.5) fill the workers. **The ray casts are native as a whole now ([[raycast-native]]): 2 missed refreshes instead of 50 in an explosion.** With the tree ([[kdtree-native]]) and the physics ([[physics-native]]) native, too: 0 (one run) |

## Found in a trace (2026-12-29): most of what is left is ours

48 s, 17 refreshes without a new picture: **10 times our frame came after gamescope had chosen** (its choice: 2 to 5 ms before the refresh; our call: 6 to 7 ms as a rule, and gamescope takes note of it up to 4 ms later). 4 times the kernel's worker began
too late, twice gamescope was woken 2 ms late, once open. With the deep queue of before another frame covered for a late one; with `KZ_LEAVE_OUT` none does. **`KZ_ARRIVE=13`: 1.2 a minute instead of 11.8 (6 in five minutes against 118 in ten), 17.7 ms from the last commands to the screen instead of 30.**
11: 6.8 a minute; 15: 1.2. **Then the call tied to the refresh itself (`KZ_BEAT=3`, the user's idea: a fixed grid would drift): 8 repeats in nine minutes standing, turning and shooting (b3-15: 1 in six, b3-14: 7 in three), 19 to 20 ms from the last commands to the screen.** The author's
hand-off in the same build: 7 to 8 a minute and 30 ms. The user, 2026-12-29: "START with stable framerates and high levels of performance optimization, and then work backwards from there to tune latency." Next: the user's own play with it; 3 below; then the delay.

## Leads for 1, in the order to try

This Deck (read 2026-12-29): SteamOS **3.9.5** (build 20261023.100), kernel 7.2.7-valve2-2, gamescope 3.16.30.1-2, Mesa 26.2.0-devel (steamos_26.05.19), CPU idle states C1, C2 (out in 18 us) and **C3 (out in 350 us, stays at least 700)**, C3 in heavy use.

| # | Lead | For | Against | Test | State |
|---|---|---|---|---|---|
| 1 | Gamescope wakes too late from deep CPU sleep. Its developer measured 330 to 720 us on another handheld; fixed in 3.16.30.2, SteamOS 3.9.8 | low load, any setting; the 350 us of C3 here; this Deck has no fix (`cpuidle` is not in its gamescope) | too short for the misses with 2.2 to 2.8 ms (12 of 34 logged) | C3 off for a run (root, until a restart); then the update | **ruled out here**: 11.8 a minute before (118 in ten minutes), 14.2 with C3 off (71 in five) |
| 2 | GFXOFF: the graphics core is switched off between frames | wake-up of 0.4 to 2 ms; gamescope issue 1589 (OLED Decks, open since 2024); a fixed clock does not prevent it | gamescope drew nothing on the card in the logged runs | `amdgpu_gfxoff` in debugfs (root, once per boot) | **ruled out**: 11.6 a minute without it (58 in five minutes) |
| 3 | The kernel's flip worker has normal priority and runs after gamescope's call has returned | misses that gamescope does not notice | one core left free: 3 misses against 4, 8, 9 (a minute each: too short to tell) | a trace of our own, only looks | **found in the trace: 4 of 17** |
| 4 | Newer kernels (7.2 on) can report a done flip a refresh late | the same misses; this kernel is one of them | never reported as an occasional fault on this chip | the same trace | open |
| 5 | Gamescope's lead before the refresh (2.1 ms) is too short | its own log | cannot be set from outside | `gamescopectl composite_force 1` makes it 4 ms: a diagnosis only | open |
| 6 | One layer fewer on the OLED | | | `gamescopectl paint_mura_plane 0` | open |
| 7 | Another CPU scheduler | | off in SteamOS unless chosen | `steamosctl set-cpu-scheduler lavd` | open |
| 8 | Gamescope's Vulkan layer off | one user reports smooth play (issue 1712) | loses HDR, takes the slow way | `ENABLE_GAMESCOPE_WSI=0` | last |

At 8 misses a minute a setting needs five minutes and more: that shows a halving, not a fifth. One change a run. **No update before the baseline**: it changes gamescope, kernel and driver together.

## Single long frames while walking (2026-12-29)

**Found: the port asks for another 64 MB of the card's memory in the middle of a frame, 7 to 10 ms on the Deck.** **Done: [[memory-ahead]], the miss is gone** (a small change that would suit upstream). The processor at "performance" (3.5 instead of 2.4 GHz): 47 % more power, nothing seen on the screen; a fixed graphics clock (the user's idea): 800, 1000 and automatic alike at this load, 9 of 15 W.

## For the game (list A of the report)

1. Leave a frame out instead of holding the game: built, `KZ_LEAVE_OUT`. To be the usual way under gamescope.
2. **A late engine starts at once** instead of at the next refresh (3 above); an extra frame in hand only while it catches up. First measure its own work in such a frame: earlier 15.1 ms of work and 12.4 of short waits, so it may give 36 a second, not 60.
3. Back to the usual rhythm slowly (DuckStation: an eighth of the error a frame, at most 0.26 ms).
4. The game's time in whole refreshes instead of the measured time.
5. Always ask for FIFO, four images instead of five; ask for the image in the thread that presents, right after the call.
6. The processor's own preference (`energy_performance_preference`, root): a kernel developer found 2.43 against 3.5 GHz on a Deck. For the explosions.
7. No `VK_GOOGLE_display_timing` before gamescope 3.16.30.2 (its readback wrote past its list; perhaps our crash). From 3.17 `VK_EXT_present_timing` tells when a frame was seen.

## On the PC, left open

- The beat at a fixed FRAME RATE (`KZ_BEAT=2`): even, 3 ms of delay; to become the usual way for players without a limiter. The game's own 237 is not as steady as RTSS yet (0.1 % lows 201 to 238 against 236), and in the light view frames pile up again: why is open.
- Reflex (`KZ_REFLEX=1`) works and is no more even than our own wait. To save delay it would have to hold the game's start, not the done frame. Anti-Lag 2 has never run.

## To try (2027-01-01): MAILBOX against FIFO on the Deck

The user: "If be more intered in seeing if FIFO helps on the steam deck." Their frame limit was on in every run so far, and then both are FIFO. The menu has PRESENT MODE for it now ([[present-mode]]): the user compares with the Deck's limit OFF. No runs of ours there without their word.

**First try (the user, 2027-01-01, 43 minutes on the version with the option):** "They seemed more or less the same, but it's hard to tell, I will have to do some more testing". Their log: FRAME RATE 90 while they switched, FIFO from then on; no error. Battery at 90 FPS: "shown at around 3 hours".

## Timeline

- 2026-12-28, evening: first runs on the Deck; the user finds the graphics clock held at 1,000 MHz.
- 2026-12-29: the beat, the overlay, gamescope's log against ours, a frame left out, the research, the baseline.
