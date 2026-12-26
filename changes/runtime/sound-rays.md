---
id: sound-rays
title: "KZ_SOUND_RAYS=ms: the rays that tell what muffles each sound are cast as often as on the console, not in every frame"
digest: "Leave it off: above some 150 fps it makes the game start one effect 100 times a second, and they pile up. When not asking, +116 must be 0."
chapter: often
plain: "To know what muffles each sound, the game casts some 145 rays through the level in every frame. Now as often as on the console, 30 times a second."
gain: "SPU work 38 → 31 ms a frame, but off again: above some 150 fps it makes an effect start over and over"
area: runtime
status: active
default: off
origin: ours
upstream: no
files:
  - runtime/src/tick.cpp
  - tools/ppurecomp/hooks.txt
symbols:
  - sub_00652328
  - sub_00653988
  - rays_apart
settings:
  - KZ_SOUND_RAYS
tests: []
docs:
  - data/second-level-2026-12-25.txt
  - data/pile-of-effects-2026-12-26.txt
issues:
  - "[[gpu-starved]]"
  - "[[drop-in-long-play]]"
  - "[[spu-work-on-the-gpu]]"
depends_on: []
related:
  - "[[ray-memory]]"
  - "[[tick-spread]]"
checked: 2026-12-26
---
## What it does

For its sounds the game casts rays through the level: from the ear to each sound, from both to the open, and a few that turn a little each time. 120 to 148 in the second level, some 40 us each. sub_652328 asks them once per drawn frame
(from sub_27BE80), four tasks elf04 (KdTreeSpu) answer, sub_653988 takes the answers in the next frame and moves the sounds' values towards them. On the console 30 times a second; at 230 fps they were the second largest SPU program.
With `KZ_SOUND_RAYS=33` they are asked when 33 ms have passed.

## Invariants

- In between, the word at +116 of their object (the sounds that were asked for) is set to 0. That is the engine's own sign for "nothing asked": sub_653988 then returns at once.
- sub_653988 smooths by the time it is given: it gets the sum of the frames since the last answers (0.25 s at most).
- The physics thread starts elf04 as well, with each physics step, and others ask rays of their own (sub_20987C, 68FA88): not touched.

## Interactions

- Time between calls is real time, so it goes on in a pause.
- Hooks two functions: the game code is built anew.

## Evidence

[Data](../../docs/data/second-level-2026-12-25.txt), 4 and 5. Second level, still:

- **SPU work 38.0 to 31.0 worker-ms a frame** (elf04 5.84 to 0.90); the middle frame 4.65 to 4.19 ms while jobs are recorded.
- Together with [[task-slots]]: at the monitor's side of the limiter 1 % low 182 and 188 to 194 and 195 fps, frame to frame p99 1.45 and 1.31 to 1.11 and 1.09 ms. **Raw lows and the longest frame: no change beyond the noise.** Swinging: none.
- Six cores: 1 to 6 % on the 1 % low.
- **Not heard by anybody yet:** whether sounds behind walls are muffled as before is for the user's ear.

## History and pitfalls

- **2026-12-26: it makes the pile of [[drop-in-long-play]]** ([data](../../docs/data/pile-of-effects-2026-12-26.txt)). On the user's route 825 stuck effects with it, 8 without; 0.1 % low of the last 40 s 111 against 219 fps. Added to a set of switches without the pile, it brings the effect back.
  With 33 ms and 141 fps (5 frames) it does not happen, at 237 fps (8 frames) it does. **Not known:** what in the game waits for an answer and starts the effect anew. Until that is known a shorter time only hides it.

- 2026-12-25: first version left out only the asking: the game ended in the first frame after loading (sub_653988 read answers through an empty pointer).
- elf04 is called "kd-tree" in older notes and was taken for the building of a tree. It answers rays.
