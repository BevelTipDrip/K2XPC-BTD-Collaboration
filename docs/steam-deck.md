# Our build on the Steam Deck

How a build of ours gets to the Deck (first done 2026-12-28, the user: "can you push the game files, and the newest build of this to my steamdeck over SSH?"). What the Linux version is and how players start it: upstream's
`docs/STEAMDECK.md` in the code. The Deck is `ssh deck` (key login, set up for MediEvil; the address is in the PC's ssh configuration and does not belong here).

## What is where on the Deck

| | |
|---|---|
| `~/Applications/K2XPC-BTD-x86_64.AppImage` | our build, what the user plays; which version: [START-HERE](START-HERE.md) |
| `~/K2XPC-BTD` | all it writes: game code, saves, settings, log (`userdata/k2xpc.log`), `k2xpc.cfg`. An official K2XPC would use `~/K2XPC`: the two never meet |
| `~/K2XPC-BTD/switches.txt` | our switches, one a line. An empty file: as upstream made it. Deleted: written anew |
| `~/Games/Killzone2` | the game folder, without PS3_UPDATE (18.7 GB; `scan_folder` in k2xpc.cfg points there) |

## A new build

1. `git archive -o work-src.tar <branch>` in the code: our current line ([START-HERE](START-HERE.md)). The branch needs `feature/linux-build` (below), which our line has.
2. In Debian under WSL, once: `tools/linux/deck/prepare.sh <folder with the three downloads>`; then for each build `tools/linux/deck/build.sh <work-src.tar> <util_shaders.inc of the Windows build> <Vulkan SDK>`: three minutes.
3. `scp` the AppImage to `~/Applications`, and compare the sums.
4. The game code, if `tools/` or `sdk` in the package has changed: BUILD GAME CODE on the setup screen, or over SSH `K2XPC-BTD-x86_64.AppImage --build-game <EBOOT.elf>` with `KZ_DISC=<the disc's folder>`, in a unit of its own
   (`systemd-run --user --unit=k2xpc-build`), so that it goes on when the connection ends.
5. The game files, once: `tar -cf - --exclude=... <folder> | ssh deck 'tar -xf - -C ~/Games/Killzone2'`: under two minutes over Wi-Fi 6.

**A start of the game there needs the user's go like any other.** Clang and Python for the Deck, SDL and the film decoder come from upstream's own AppImage; only the program, `sdk`, `tools` and `AppRun` are ours.

## What had to be corrected (`feature/linux-build`, 2026-12-28)

- **Two hooked functions stood in `k2xpc_game.def` as well (`sub_000622C0`, `sub_004E0750`): twice in the program, it does not link.** On Windows the program's own win. `linux/game/exports.py` leaves them out now; the list itself stays, as the
  launcher's stamp counts it and a change makes every player build again. **Pull request 133 has the second one: it does not link with upstream's Linux scripts.** Our check on Linux (`tools/linux`) had linked without the trampolines.
- In `work` only, not in the pull request: `pipe` is a function of the C library; Windows' jump buffer, `QueryThreadCycleTime`, `Beep`, the F8 key, the unhandled-exception filter; `mem_mapped` and `section_alone` in the part for Linux.

## What the Deck's settings do to the pacing (2026-12-29)

The user: "We may want to do some research into the other frame pacing related settings the deck has". Read in gamescope's source (master of that day; the Deck runs 3.16.30.1+), with what we have measured. Not tried is marked.

| Setting | What it does | What follows |
|---|---|---|
| **What the user found best, playing (2026-12-29)** | refresh rate 60, Allow Tearing on, frame limit disabled; FRAME RATE 60 in the game | the test app with `KZ_BEAT=3` |
| **80 Hz (2026-12-31)**: frame limit disabled; in the game FRAME RATE AUTO, FRAMES AHEAD 2 (AUTO from [ahead-auto](../changes/renderer/ahead-auto.md) on), LEAD AUTO | calls even to 0.1 ms, 7 ms to the screen | 0 to 2 refreshes in 15 s without a new picture, 36 ms of delay instead of 55 with the limiter on; with FRAMES AHEAD at AUTO 18 ms, but 17 to 28 missed while standing ([data](data/skin-groups-2026-12-31.txt)) |
| Graphics clock fixed (1000, 1200) or automatic, at 80 Hz | the processor mostly at its base clock (2.42 GHz) in all three, the work of a frame the same. It boosts to 3.5 when there is more to do, in the same view anything from 0 to 100 % of the time | 80 held in all; 1 to 6 refreshes in 15 s without a new picture |
| CPU governor "performance" (`steamosctl set-cpu-scaling-governor`) | 3.5 instead of 2.4 GHz, 13.4 instead of 9.1 W | no fewer missed refreshes. **Going back to powersave leaves energy_performance_preference at "performance"**: restart, or as root write balance_performance |
| Frame limit on, any value | every swapchain is made FIFO, whatever the game asks for (layer/VkLayer_FROG_gamescope_wsi.cpp, `forceFifo`): each frame waits its turn | done frames pile up: 58 ms from the call to the screen at 60. A 2022 test by camera found 32 to 34 ms of delay without the limit, 76 with it at 60 ([KitGuru and others](https://www.tomshardware.com/news/steam-deck-framerate-limiter-egregiously-raises-input-latency)) |
| Frame limit and refresh | the limit also picks the screen's rate: the highest that is a whole multiple of it (`_update_app_target_refresh_cycle`), 0.6 s after it was changed | the game follows it within a second (`feature/screen-rate`) |
| Frame limit off | the game's own present mode holds (newest frame at each refresh) | the queue should go; the beat is the limiter then. **Not tried** |
| Allow Tearing | only for frames presented "at once", and never while an overlay lies over the picture or gamescope draws itself (steamcompmgr.cpp, FlipType) | nothing for us: the port has not used that mode on the Deck in any run |
| Performance overlay | one layer more. (Written here first: three layers make gamescope draw itself. Wrong: `kDisablePartialComposition` is true in 3.16.30.1, and our logged lead of 2.15 to 2.2 ms means it did not draw.) | shooting at MSAA 4x: 15 to 36 missed refreshes in 25 s with it, 4 and 12 without. Why is open |
| Scaling filter: FSR, NIS, sharp or pixel | gamescope draws the whole picture itself | leave it at linear. **Not tried** |
| HDR, colour sliders, a mouse pointer that shows | can force the same | **Not tried** |
| Manual graphics clock | takes power from the processor (15 W for both) | no clear difference in our runs |

**Research of 2026-12-29** (five parts and a report, on this PC only: `<workspace>/captures/research/`; the user: "launch an in depth research session into frame pacing on the deck"). What it changes:

- **The best-documented cause of the misses:** gamescope wakes 0.33 to 0.72 ms late from deep CPU idle (measured by its developer on a Legion Go 2, [commit](https://github.com/ValveSoftware/gamescope/commit/055902caf13dd24cc2719882bd63244152cada0b)). The fix is in 3.16.30.2 and, by Valve's notes, in SteamOS 3.9.8 (2026-12-10). This Deck says `3.16.30.1+`: without it, unless packaged in. Too short for the misses with 2.2 to 2.8 ms.
- Second suspect: GFXOFF, the graphics core switched off between frames. A fixed clock does not prevent it.
- "missed vblank" in gamescope's log means only that its drawing took longer than its lead; what goes wrong in the kernel after that is never logged.
- The red zone cannot be changed from outside: the code that reads the property is switched off.
- `VK_GOOGLE_display_timing`: its readback wrote past its list before 3.16.30.2; a candidate for our crash.
- **For the 33 ms runs in explosions:** let a late engine start at once instead of at the next refresh. First measure its own work.
- **Before any update of the Deck:** ten minutes of the still view as a baseline, then the deepest idle state off (root), then the update. An update changes gamescope, kernel and driver together.

**The trap with the limit** (the user, 2026-12-28: "The decks limit for the game is actually 60, but without the game started, it reads 90. You need to watch out for that trap."): Steam keeps limit, refresh rate and tearing per game. Read them while the game runs; `k2xdeck.py` prints them for each view.

## First session there (the user, 2026-12-28, an OLED Deck, frame limit 60, the pacing changes off)

The user: "The frametime graph on the deck shows that some frames can take as little as 3mS, while other can take as much as 40. They average out to be <16.66ms, so you can still get an even pacing to the display when this is happening."

- From the log (300 frames at a time, the drawing thread's flips): the average is at 16.7 ms nearly throughout. Even stretches: 95 % 20, 99 % 21 ms. Uneven ones: 95 % 33, 99 % 35 to 43, longest 37 to 62: over 5 % of the frames miss one refresh, and
  short ones follow.
- Not two clocks: the port follows the screen when the limit changes it (90.004 to 60.003 Hz). Not the card: 12.2 ms a frame in an uneven stretch, 13.7 in an even one. The drawing thread some 4 ms. What it is is open: a recording is needed (`KZ_WAITS`).
- **To try: FRAME RATE UNCAPPED in the game, the limit of 60 left to the Deck.** On the Deck it stands at MONITOR: the engine lets a frame go at a refresh only (docs/INPUT.md, docs/PC_SETTINGS.md), so one that is ready just after it waits for the next:
  33 ms, and the one after it comes at once. That is the pattern [inferred]. UNCAPPED gives a blank 1,000 times a second, so there a frame waits 1 ms at most: what the PC plays with, where this is no cause.
- The depth for hidden objects was 2.16 frames old: 36 ms. `KZ_TICK_SPREAD`: 94 % of the ticks "after catching up": four frames a tick leave it no room.
- 393 waits for shaders, 5.9 s, in this first session only.
- Since then on for the next one: `KZ_POST_AT_ONCE=1`, `KZ_PRESENT_THREAD=1`. To be seen in the log: "none in reserve n times in the last 6000". If the present call does not hold there (gamescope), the thread has nothing to pace it: then `KZ_CAP=60`.

## Not tried yet (2026-12-28; much has been measured since: [deck-pacing](../issues/deck-pacing.md), [deck-battle](../issues/deck-battle.md))

Everything about speed there. The first set of switches is what we play with on the PC, without `KZ_FRAMES_AHEAD=2` and `KZ_PRESENT_THREAD` (each up to 16 ms of delay at 60 fps) and without `KZ_VERTEX_VRAM` (only tried with NVIDIA).

## Queues, and the presenting thread (2026-12-28)

`vulkaninfo` on the Deck (RADV VANGOGH, Mesa 26.2.0-devel): **one** queue that can draw, four compute queues, one for sparse memory. With a display both the drawing and the compute queues can present. The RTX 4090 has 16 that can draw.

So [[present-thread]] cannot do there what it is for: with one queue the present call keeps the recorder from sending. The last session had it on (switches.txt since 03:53): "none in reserve 5736 times in the last 6000". Frames of the two sessions of that night, by stretches of 300 (upstream's own log line; other scenes, so weak):

| Session | FRAME RATE | Stretches | 95 % of the frames under | 99 % under |
|---|---|---|---|---|
| before, without the thread | MONITOR | 129 | 21.5 ms | 26.7 ms |
| after, with it | MONITOR | 14 | 23.5 | 31.2 |
| after, with it | UNCAPPED | 8 | 31.9 | 38.1 |
| after, with it | **60** | 9 | **20.2** | **21.4** |

**These are the moments at which the queue got to a flip, not those at which a frame was seen**, so they do not say whether the picture is even. The user, 2026-12-28: "The deck has two frametime graphs [...] The first graph can swing wildly while still giving flat frametimes on the second graph, and it's the stability of that second graph that gives smooth motion/panning on the deck." And: "In my testing, the dedicated present thread made it easier to get that second graph flat." So the thread stays on there. Why it helps with one queue is not known; it also has five images in the swapchain instead of three, so gamescope can hold more of them [a guess].

**To measure what is seen:** on the Deck the driver (gamescope's layer) offers `VK_GOOGLE_display_timing`, `VK_EXT_present_timing` and `VK_KHR_present_wait`: when each frame was really shown can be asked for. Not built yet. Whether `pr/even-frames` should be on with one queue too waits for that.

## Automatic runs from the PC (since 2026-12-28)

The user: "do you think you'd be able to set up automated testing on that the way it's set up on my PC? That would be incredibly useful."

`py -3.14 kb/tools/k2xdeck.py run NAME --settings fps=60 --set KZ_...=... --views still,swing,fire --seconds 25 [--save corinth-sands]`: a minute and three quarters for two views. It starts the test app through Steam, so gamescope shows it as any
game; `deckrun.py` there goes through the menus to a kept save **on a copy of the saves**, plays the views, writes down when each frame was presented and when it was shown, and quits. `setup` copies the script and the saves.

- **Only when the user has said that the Deck is free:** nobody can see from the PC whether somebody holds it. It refuses while a game runs there.
- The test app is `~/Applications/K2XPC-BTD-test-x86_64.AppImage`, added to Steam's library with SteamOS's own `steamos-add-to-steam`. Started by hand it takes the next of three ways to present each time (`AppRun-test`).
- A new test version: `deck/build.sh`, then `deck/pack-test.sh <folder>`, `scp`. What the user plays with stays apart. The test app has a start script of its own (AppRun-test): an AppImage straight from `build.sh` in its place opens the launcher and never takes the job ("Steam did not start the test app", 2026-12-31).
- `steam steam://rungameid/<number>` has to be waited for: sent to the background it never reaches Steam. The number comes from `shortcuts.vdf`: the entry's appid << 32 | 0x02000000.
- **Nothing keeps the Deck awake, and nobody asks for its sleep timer to be off** (the user, 2027-01-01; why: [deck-black-after-tests](../issues/deck-black-after-tests.md)). `k2xdeck.py run` refuses without `K2X_DECK=agreed`, which is set only
  when the user has agreed to that series. They are told when to wake the Deck, and `--wait 7200` starts the run when it answers. (Until 2027-01-01 `systemd-inhibit` kept it awake: never again.)
- **How runs are compared**, and why one run each does not tell two versions apart: [test-scenes](test-scenes.md#comparing-runs).

## The pull requests there, and what the processor does (2026-12-28, evening)

[Data](data/deck-pull-requests-2026-12-28.txt). `k2xdeck.py run NAME --program up` is the author's version, `--program prs` the pull requests, both with the author's game code and without our switches.

- At FRAME RATE 60, second level, standing and turning: 1.1.2 46.5 and 52.4 fps, the pull requests 50.7 and 55.2, with HALF-RATE PARTICLES at 55+ FPS 59.5 and 58.7.
- **The main thread sets the pace there**, 10 of 16.7 ms. A core of its own does harm (`--pin main`): it gets 4 to 8 % faster, all others lose more. With the queue thread on the other half of that core (`--pin pair`): turning 5.7 to 3.6 % late frames, standing 0.9 to 1.3: one run, to be repeated.
- About a fifth of all the time goes into running the SPU machine (job manager, transfers, signals), more than into any single program. The clock is read with four divisions each time: some 2 %.
- `perf` is there and works for our own programs without rights: `~/K2XPC-BTD/auto/perf.sh NAME PROGRAM` beside a run writes tables by file, thread and function.
- `count.sh NAME PROGRAM` beside a run reads the processor's own counters by thread. [The main thread waits for data](data/main-thread-code-2026-12-28.txt), not for code: large pages for the code are worth 2 to 4 %.
