---
id: particles-half
title: "KZ_PARTICLES_HALF=1: the particles are worked out in every second frame, spread over two"
digest: "Off since f495187: no gain left after the native rewrites, and it needs particles-before. If on: a system taken out must end the update (half.cut)."
chapter: often
plain: "The particles were worked out in every frame. Now an update starts in every second one, with the time of both, and has two frames to finish, so the work is spread evenly."
gain: "SPU work 27 → 20 ms a frame; on six cores 1 % low 118 → 149 fps; nothing any more after the rewrites: off since 2027-01-01"
area: spurs
status: active
default: off
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/154)
files:
  - runtime/src/particles.cpp
  - runtime/src/before.cpp
  - runtime/src/before.h
  - runtime/src/gcm.cpp
  - runtime/src/runtime.cpp
symbols:
  - sub_004E0750
  - own_blocks
  - own_advance
  - let_go
  - lock_of_ours
  - gcm_map_extra
  - mem_alloc_at
settings:
  - KZ_PARTICLES_HALF
tests: []
docs:
  - data/bridge-main-thread-2027-01-01.txt
issues:
  - spu-work-on-the-gpu
  - main-thread-waits
depends_on:
  - particles-before
  - list-halves
related:
  - particle-feeders
  - ray-memory
  - frames-ahead
checked: 2027-01-02
---
## What it does

**Off in our builds since f495187 (2027-01-01).** The public release 0.2.0 still has it on.

The console worked the particles out 30 times a second, this port once a frame: 230 times. With the switch an update starts in every second frame (sub_4E0750), gets the time of both, and may take two frames. Meanwhile the lists show the
update before, for two frames ([[particles-before]], which it needs). World positions stay right: only the particles' own movement comes at half the rate, some 115 steps a second.

**Three things were in the way:**

1. **Vertices live longer.** All vertices and commands lie in 90 shared blocks of 256 KB. A mark on each says when it is free (frame << 28 | place): 5 frames ahead at most, and what lies ahead of the current frame is thrown away at the start of
   each frame (sub_44D10). So the update gets 16 MB of its own (2E000000, seen by the card at the engine's own distance, 20300000 less), with a table and a label of ours that count updates.
2. **The card stopped at the update.** A frame's commands hold a jump to itself that only goes when everybody who writes for that frame is done; the update has a share in that lock (+30168 of the manager: the jump, a count, what replaces it).
   The frame draws an earlier update, so the share is given back when the lists start. The jobs get a lock of ours. **This also holds for [[particles-before]] alone** and is on there.
3. **elf13 leaves out systems not of this frame.** What it reads of the update shown gets the number of the frame shown (`before::shown_in`).

## Invariants

- **A system taken out (sub_4DFDF0) ends the update with this frame** (`half.cut`). Its memory is used again at once, and the bytes kept of it would show through in what lies there then. Seen as one wrong byte in a texture: `format 000785EE`, 64 x 64
  with 7 levels, all right but the last byte.
- The lock is given back when the lists start and not before: others may take a share until then, as the engine has it.
- An update is drawn from the start of the next one until the start of the one after: `own.last`. Never free its blocks sooner.
- Not more than 5 updates between the card and the newest: marks cannot say more.
- 2E000000 to 2F000000 is not scene data: `before::keep` must leave it out.
- The engine's count of blocks must not be changed: 60 to 76 of the 90 are in use, and it hangs with 50.

## Interactions

- [[frames-ahead]]: the card is up to 3 frames behind, which is why the marks do not reach.
- **[[list-halves]] needs its own blocks (`KZ_LIST_BLOCKS`, on):** with this mode the game gets further ahead, more shared blocks are in use, and the geometry pass was left in one part more often. Shooting then was **worse** with this mode
  in three of three pairs (1 % low 162 to 167 down to 152 to 158 fps). With own blocks it is not.
- Something that throws particles and moves fast (the weapon's muzzle, a rocket) has them 2 to 3 frames behind it, not 1. To be judged by eye.

## Evidence

[Data](../../docs/data/particles-half-2026-12-25.txt). Second level, standing, our other switches on:

| | Without | With |
|---|---|---|
| SPU work a frame, all workers | 27.2 ms | 20.2 ms |
| 1 % low of the presents, all cores | 181, 182, 193 fps | 219, 229, 235 fps |
| before the limiter, 1 % / 0.1 % low | 168 to 175 / 145 to 152 | 175, 176, 197 / 150, 155, 168 |
| **six cores:** middle frame | 4.95, 5.58 ms | 4.46 to 4.48 ms (three runs) |
| **six cores:** 1 % / 0.1 % low before the limiter | 118, 122 / 108, 117 | 149, 151, 149 / 136, 139, 134 |

**With [[list-halves]]' own blocks, everything as played** (KZ_LIST_HALVES=4; before the limiter 1 % / 0.1 % low, frame to frame p99, presents 1 %):

| | Before | Own blocks | Own blocks and this |
|---|---|---|---|
| standing | 176 / 157, 2.17 ms, 201 | 185 / 169, 1.94, 220 | **199 / 176, 1.23, 236** |
| swinging | 173 / 146, 1.84, 176 | 177 / 164, 1.65, 179 | **179 / 162, 1.00, 179** |
| shooting, two runs | 167, 170 / 151, 157, 1.64, 1.38 | 173, 168 / 151, 147, 1.27, 1.21 | **174, 173 / 160, 160, 0.90, 1.05** |
| six cores, standing | 118 / 108, 5.21, 121 | | **157 / 143, 3.15, 172** |
| six cores, swinging | 131 / 118, 4.17, 132 | | **153 / 140, 3.17, 158** |

The most there is to win (no updates at all, but a fifth of the draws missing too): 211 / 183 fps, on six cores 217 / 204. At the wall of the first level nothing changes, that view is at the limiter. No flashing, the same number of draws.

## History and pitfalls

- **2027-01-01, no longer worth it** ([data, part 16](../../docs/data/bridge-main-thread-2027-01-01.txt); the user: "I thought we turned half rate particles off, because it was no longer needed after all of the re-writes?"). It was still on. On the PC, second level at the
  237 cap, standing and shooting, on eight and on six cores: 1 % low 237 with half rate, with every frame, and with every frame without [[particles-before]]. Both off in our builds since f495187.
- **2026-12-28, open, from the upstream author:** nothing asks for the frame rate: at 30 fps particles are worked out 15 times a second. **Done the same day, in `work` since e66dd85:** `KZ_PARTICLES_HALF=1` halves from about 111 fps on and stops below 100; 2 from about 55, off below 50; at 30 fps always every frame (the user: "I'd say having a limit for 30 FPS, and then allowing the option for half rate at 60 or above would be a good path forward."). Upstream wants it as an option, off.
- **2026-12-26: another way for systems taken out, built and not merged** (888343c, `feature/particle-put-off`): the engine's own. While the byte at +30175 of the manager is 1, what is put in or taken out goes into two lists (+178, +184) and is done after the queue. No wait, nothing struck out, no
  early end: exactly every second frame starts an update. Forced: 2,500 systems taken out, none ended. **But no faster:** 1 % / 0.1 % low 223 / 202 fps against 222 / 197 with some 60 a second taken out. It was built as the cause of [[drop-in-long-play]], which it is not. To be merged when that is
  closed, as it is simpler and spares the workers.

- **2026-12-25, in the clean series for upstream: left out** ([data](../../docs/data/series-15-2026-12-25.txt)). On top of its fifteen steps this and [[particles-before]] give 4 % standing and nothing in motion; on six cores the average 186 to 204 fps, the lows as before,
  and the change from frame to frame worse, 1.74 to 2.5 ms (two runs). In our build, with more taken away around it, it pays (above).
- 2026-12-25: built. First without 1 (the card read vertices as commands), then with fewer blocks for the others (hung), then without 2 (every second frame 2.5 ms longer: the main thread waited for the card, the card for the update).
- **One crash in the first 8 runs, before `half.cut`** (run pz6-3, in the same ms as a system taken out). The cause is inferred from the one wrong byte, not forced: a test that takes systems out has to hold a reference, or the game itself uses freed
  memory, and then nothing is used again. That lists read a system's memory after it is gone was my first idea and is wrong: measured, 0 of 700 pieces.
- **One frame of 298 ms** (run py6-1, six cores): the card did nothing for 295 ms and its own work was normal. Not seen again in 28 runs (longest frame there 9.7 ms). Not explained.
- With `half.cut`: 22 loads of both levels, standing, walking, shooting, on eight and six cores, none ended early (12 of them before [[list-halves]] had its own blocks).
- **2026-12-28, still worth it?** (the user: "it might be less critical") Yes ([data](../../docs/data/particles-half-again-2026-12-28.txt), in turns within one run): on six cores standing 1 % low 137 to 224 fps, the average from 219 to the cap, shooting 139 to 158; on eight cores nothing standing, shooting 30 late frames to 4. In an explosion on six cores no difference.
- **2026-12-28, on the Steam Deck it is what holds 60** (overturned: before the native particle programs and [[particle-groups]]; not measured at 60 since) ([data](../../docs/data/deck-presenting-2026-12-28.txt), automatic runs, one each): second level at 60, `KZ_PARTICLES_HALF=2` (from about 55 fps on) against full rate: average 54 to 60 fps standing, 57 to 59 turning; frames shown more than 2 ms off 14.6 to 1.8 % and 10.9 to 5.5 %. With 1 it is off there (from 111 fps on). The Deck's app of that day has the older code: half rate at any frame rate.
