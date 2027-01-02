---
id: sound-rays
title: "KZ_SOUND_RAYS=ms: the rays that tell what muffles each sound are cast as often as on the console, not in every frame"
digest: "A new sound is asked for in the frame it begins in, or it is heard unmuffled until asked: a pop. Frames without questions still call 507B60 and 507FA8."
chapter: often
plain: "To know what muffles each sound, the game casts some 145 rays through the level in every frame. Now as often as on the console, 30 times a second."
gain: "SPU work 38 → 31 ms a frame; six cores, moving the camera: 1 % low 144 → 159 fps"
area: runtime
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/tick.cpp
  - tools/ppurecomp/hooks.txt
symbols:
  - sub_00652B30
  - sub_00653988
  - sub_009E3780
  - rays_apart
settings:
  - KZ_SOUND_RAYS
  - KZ_SOUND_RAYS_NEW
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
checked: 2027-01-02
---
## What it does

For its sounds the game casts rays through the level: from the ear to each sound, from both to the open, and a few that turn a little each time. 120 to 148 in the second level, some 40 us each. sub_652328 asks them once per drawn frame
(from sub_27BE80), four tasks elf04 (KdTreeSpu) answer, sub_653988 takes the answers in the next frame and moves the sounds' values towards them. On the console 30 times a second; at 230 fps they were the second largest SPU program.
With `KZ_SOUND_RAYS=33` they are asked when 33 ms have passed. In the frames between, listing (sub_652B30), taking (sub_653988) and using the answers (sub_9E3780) are left out together, and the queue of all rays is served as ever.

## Invariants

- **sub_507B60 (wait, give out answers) and sub_507FA8 (send what has gathered) in every frame**, at the places where the sounds call them.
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
- Not heard by anybody until 2027-01-02, though it was on since 2026-12-26 and in three releases: see History.

## History and pitfalls

- **2027-01-02, verified by ear:** asked whether the popping sounds are gone on the Deck, the user: "Confirmed, it is fixed." (a008f08, in their versions since 03:45 that day.)
- **2027-01-02: small loud pops, in all our releases since 0.1.0** ([data](../../docs/data/popping-sounds-2027-01-02.txt), [[popping-sounds]]). A new sound waits up to 33 ms for its first answer and is heard until then as if nothing stood in between: 25 pops in 37 s for none.
  **Mended since a008f08** (`feature/sound-rays-new`; `KZ_SOUND_RAYS_NEW=0`: as it was): asked at once when a sound begins (sub_0064D0F8 says so; the list alone misses one that lies where another has just ended). None left at 237 and 90 fps; with it on
  and off by turns of 5 s within one recording all 15 pops lie in the turns without. On the Deck 0.85 to 1.18 ms of worker time a frame for elf04 (two runs by turns of 3 s), no difference in the missed refreshes that chance would not give.
  A commit of 2026-12-26 (72f9cf1, "a new sound is asked for at once") had most of it: made against the pile of effects, where it was not the cause, and so never taken over.

- **2026-12-26: the first version made the pile of [[drop-in-long-play]]** ([data](../../docs/data/pile-of-effects-2026-12-26.txt), E): 825 stuck effects on the user's route, 0.1 % low 111 instead of 219 fps. **All rays of the game share one queue**, and only sub_507B60 gives out answers.
  The sounds call it in every frame and so do it for everybody. In the frames left out an object that asks for the ground below had no answer, stopped its effect, and began it anew with the next.
- **Two explanations before that were wrong**, both fitted what was known: the answers used without having been asked for, and new sounds that wait too long. Each took one build and one run to refute. The log of who makes the effects, and who ends them, decided it.
- It did not show in the short tests of 2026-12-25: those stood in places without such an object.
- 2026-12-25: first version left out only the asking: the game ended in the first frame after loading (sub_653988 read answers through an empty pointer).
- elf04 is called "kd-tree" in older notes and was taken for the building of a tree. It answers rays.
