# What upstream added from 1.1.3 to 1.2.1, against our release/btd-0.1

**Taken over since, the same day** ([upstream-features](../changes/runtime/upstream-features.md)): the mouse in vehicles and at mounted guns, aiming that follows the zoom, HEAD BOB, VIBRATION STRENGTH, CHARACTER DETAIL, ranks, the shortcut and the
folder; SOFT shadow edges in a way of our own ([sharp-shadows](../changes/renderer/sharp-shadows.md)). Not taken: its frame pacing, the package without Python. So "In ours: no" below is the state of the morning.

Read on 2026-12-31 in upstream's diffs, docs and release texts (v1.2.1 = 86e3b08), by a sub-agent; the settings' names and what is in ours were looked up again in the code. Nothing was built or run. The user: "Upstream has also
added some worthwhile features that I was considering myself". Costs and tests are upstream's own statements. Effort goes by text conflicts (`diff3`) and by which functions we have changed.

## Features

| Feature | What a player gets | Since | Default, setting | In ours | Effort |
|---|---|---|---|---|---|
| SHADOW DISTANCE | shadows of soldiers, vehicles and loose things farther away | 1.1.4, 1.1.6 | 100 %, `shadow_distance` | yes | |
| STEADY SHADOWS | shadow edges do not shift while walking | 1.1.5 | off, `shadow_steady` | yes | |
| GOD MODE: NO HIT EFFECTS | god mode without blood and shaking | 1.1.4 | off, `cheat_god` 2 | yes | |
| Mouse in tank and exoskeleton, at mounted guns; field of view there | the view goes where the mouse goes and stops with it | 1.2.0 | always on with INPUT DELAY: REDUCED | no | medium: `kbm.cpp`, with our mouse work |
| VEHICLE VERTICAL | up and down speed in vehicles | 1.2.0 | 70 %, `vehicle_vertical` | no | with the row above |
| Aiming follows the zoom | turning slows as much as the sight magnifies | 1.1.9 | always on, no switch | no | medium: `kbm.cpp` |
| HEAD BOB | off: the view is still while walking, running, reloading | 1.1.9 | on, `head_bob` | no | easy |
| VIBRATION STRENGTH | a slider | 1.1.9 | 100 %, `vibration_strength` | no | easy |
| SHADOW QUALITY: 4096 SOFT | sharp at the feet, softer farther away; sun and lamps | 1.1.9, 1.2.1 | not default, `shadows` 4097 | no | easy to medium: shaders and pipelines |
| CHARACTER DETAIL | soldiers keep their detailed models up to 3 times farther | 1.1.9 | 100 %, `character_detail` | no | easy; test with FRAMES AHEAD 2 |
| RANKS AND UNLOCKS | Skirmish earns points, ranks, medals, unlocks, multiplayer trophies | 1.1.9 | off, `ranks` in skirmish.txt | no | easy |
| DESKTOP SHORTCUT | starts without the launcher; takes the place of `K2XPC Skip Launcher.exe`, which 4 of 69 scanners flagged | 1.1.7 | a button | no: ours still has the exe | easy |
| CHOOSE FOLDER takes the game's own folder | finds updates and maps beside it | 1.2.1 | on | no | easy |
| No Python in the download | against false virus alarms, 61 MB for 72 | 1.1.8 | | no | hard: the translator in C++, ours is changed in Python; everybody builds the game code anew |

## Fixes

- In ours: the crash after The Cruiser's bridge (#156), missions stuck after a checkpoint in speech (#145). Our own way: parts missing at LEVEL OF DETAIL above 100 % (17cd640).
- **Not in ours:** the right stick stops when a mouse beside the controller moves by one count (#122, 1.2.1); the freeze at the end of a Skirmish match (#171, 1.1.8, `entity_links.cpp`); a loaded save keeps the old field of view until one aims (1.2.0);
  the view jumps while the sights go up (1.2.1, most likely from 1.1.9's zoom).

## What meets our work

- **Its frame pacing (1.1.5): not together with ours.** 15 conflicts in `vk.cpp`, `gcm.cpp`, `state.cpp`, and two that Git does not show: our two queue threads go past its count of flips, and both would correct the game's clock. By upstream's text not tried on a variable screen.
- **`kbm.cpp` from 1.1.9 to 1.2.1 as one package** (4 conflicts; one by one 8 and 6). New code there reads `hand()`: what is for the picture needs `hand_shown()` in ours ([[mouse-cut]]), else turning there loses the even cut without a word.
- 4096 SOFT: look at the picture at MSAA 4x. CHARACTER DETAIL: more of the 90 shared blocks a frame ([[frames-ahead]]) [inferred].
- Our `docs/PC_SETTINGS.md` describes parts of upstream that ours has not (the outside limiter, KZ_PACING, detail_got): came in with 1.1.6.

## Order proposed

1. The input package with the right stick, zoom aiming with a switch of its own. 2. HEAD BOB, VIBRATION STRENGTH. 3. 4096 SOFT, after measuring rooms full of lamps. 4. RANKS AND UNLOCKS. 5. CHARACTER DETAIL. Beside them: the Skirmish guard, CHOOSE FOLDER, DESKTOP SHORTCUT.
Not: its frame pacing, its LEVEL OF DETAIL fix, the package without Python (for now).
