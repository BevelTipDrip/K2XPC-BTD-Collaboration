---
id: soldiers-apart
title: "KZ_MIND_START: the AI soldiers think later after a logic tick, in the frames that have room (KZ_MIND_PIECES: in pieces)"
digest: "Later helps, pieces alone do not: the two frames after a tick are full. What the engine does after the last soldier stays last; physics steps wait for all."
chapter: split
plain: "15 times a second the game thinks for all AI soldiers in one frame: what each sees, his new plan, carrying it out, walking. That was the frame after the busiest one. Now they wait until the frames that have room."
gain: "Steam Deck, the bridge at 90: 32 missed refreshes to 9 (two runs, in turns of 3 s)"
area: runtime
status: active
default: on
origin: ours
upstream: candidate
files:
  - runtime/src/minds.cpp
  - runtime/src/minds.h
  - runtime/src/tick.cpp
symbols:
  - part
  - minds_go
  - sub_00255028
settings:
  - KZ_MIND_PIECES
  - KZ_MIND_START
  - KZ_MIND_TURNS
  - KZ_MIND_TEST
tests: []
docs:
  - data/bridge-main-thread-2027-01-01.txt
issues:
  - "[[giant-ticks]]"
  - "[[deck-battle]]"
depends_on:
  - "[[tick-spread]]"
related:
  - "[[sounds-in-turns]]"
checked: 2027-01-02
---
## What it does

Built 2027-01-02 on `feature/soldiers-apart` (2a2bb92; later: c227be5). **On by itself in our builds since c0caa59** (`defaults.cpp`: start 28 ms after the tick; in up to 8 pieces on Windows, 2 on Linux), and in the user's versions on PC and Deck since 00:58. The user: "Yes, you can do all of that, the deck is awake." The user, 2027-01-02, after 10 to 15 minutes on the Deck: "nothing stood out to me."

Once in a tick the AI manager (sub_00326920 > sub_005877B0) goes through the list of soldiers (sub_00B8A658) and calls for each: what he sees (+64), his new plan (+68), both for a third of them at each tick, carrying it out (+72), walking (+76).
What that is and what it costs: [data, parts 19 to 21](../../docs/data/bridge-main-thread-2027-01-01.txt). With `KZ_MIND_PIECES=8` (the most pieces) the loop runs as ever, so the engine says whose turn it is, but the four functions only write their call down.
Then the calls are done in the same order, a part in the same frame and in each one after it. [[tick-spread]]'s hook says how many frames there are: those until the next tick, but for one (the last physics step; the first may share the last soldiers' frame). With `KZ_MIND_START=0` but for two: three at 90 fps, eight at 237, one at 60 and below.

## Invariants

- **The engine's order:** tick, all soldiers, first physics step, second. The steps are held back while soldiers are left; the tick itself does what is left before it begins.
- **After the last soldier, not before:** sub_00564450 deletes what was put off so that the loop could still use it, sub_0062A7A0 serves a queue that the plans fill. Both are held back with the loop.
- The manager works under a lock (sub_005878C0 takes it, sub_00587948 gives it back): each part takes it anew, nobody holds it from frame to frame.
- A soldier's turn (plan, act, perhaps plan and act again, move) stays in one piece. The mark at +12 after "act" means: his plan came to nothing, a new one at once.
- One who leaves the list (sub_00B8A1E4) is struck out of what is written down. The manager's own end (sub_00585DB0) drops all of it, and another manager at F2A930 does as well.

## Interactions

- Only with `KZ_TICK_SPREAD`, whose hook calls it. The second part starts 28 ms after the tick, not 16, where enough frames are left before the next one; with `KZ_MIND_START=0` in the first frame after the tick.

## Evidence

[Data, part 22](../../docs/data/bridge-main-thread-2027-01-01.txt).

- **PC, the bridge, 237 fps** (one run each): in the first frame after the tick 1.78 ms of it, now 0.34 in the longest piece (95 %: 2.68 to 0.79). The frames before the limiter vary by 0.85 ms for 1.00, longest 9.1 for 12.6. On the screen no difference: 1 % low 237.0 in both.
- **Later (`KZ_MIND_START=28`, two pieces), Steam Deck, the bridge at 90** (data, 24): in turns of 3 s within two runs: 15 to 5 and 17 to 4 missed; frames with under 15 ms in hand 12.4 to 4.0 % and 12.3 to 4.3 %.
- **Later, PC, the bridge at 237** (one run): before the limiter 1 % / 0.1 % low 154 / 129 fps for 134 / 116, spread from frame to frame 0.67 ms for 1.00; on the screen 237.0 as before.
- **In pieces at once, Steam Deck: no gain shown** (one run each): 26 missed with it, 7 without; but runs of one version lie between 7 and 35. Only 2.2 pieces a tick, in the two frames right after it, which are the full ones (data, 22 and 23). Later would be better than in pieces.
- **Forced** (`KZ_MIND_TEST=1`: at every eighth tick one soldier leaves the list and joins it while it is half done): 250 times, no crash, each struck out. In 2,012 ticks of ordinary play it never happened by itself.
- Not shown: a soldier who is deleted for good meanwhile; the test keeps him alive.
- **Not shown: that nobody reads what a soldier has decided before the next tick.** It is inferred from the order of the engine: what he decides is carried out by the objects' update, and that is in the tick (data, 23 and 24).
- Not run: 60 frames a second with `KZ_MIND_START`. By the code the soldiers then come in the first one or two frames after the tick.

## History and pitfalls

- **Two single runs of one version differ by more (7 to 35 missed) than most changes gain.** `KZ_MIND_TURNS` and turns.py compare within one run.
- 2027-01-02: built and run.
