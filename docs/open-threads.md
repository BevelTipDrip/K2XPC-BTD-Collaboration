# Open threads

What was left open in the notes, most valuable first. Made 2027-01-02 from the work items, the cards and the data files since 2026-12-28. **A thread with a work item only points to it**: the item holds the state. Take a line out when it is
done or has become an item. The order is a proposal; the user sets what is next ([queue](queue.md)).

## Waits for the user

| # | What | Where |
|---|---|---|
| 1 | Their word on the version of 2027-01-02: the AI soldiers think later, particles in every frame, the reader rests | [giant-ticks](../issues/giant-ticks.md) |
| 2 | To listen: the sounds brought up to date in turns (`KZ_SOUND_TURNS=33`, off until then) | [sounds-in-turns](../changes/runtime/sounds-in-turns.md) |
| 3 | To listen: how walls muffle sounds since the rays of the sounds are native (on, in our releases; noted 2026-12-29, never answered) | [kdtree-native](../changes/spurs/kdtree-native.md) |
| 4 | MAILBOX or FIFO on the Deck, its limit off: they compare | [deck-pacing](../issues/deck-pacing.md) |
| 5 | Did the black screen come back after the Deck runs of 2027-01-01 and 2027-01-02? If not, the item can be closed | [deck-black-after-tests](../issues/deck-black-after-tests.md) |
| 6 | The open pull requests are to be withdrawn: the wording of the closing comment, and whether it names the two faults in 152 | [upstream-contributions](../issues/upstream-contributions.md), [pull-request-152-faults](../issues/pull-request-152-faults.md) |
| 7 | The rest of the physics' queue natively: by the numbers not worth it, not asked yet | [deck-battle](../issues/deck-battle.md) |
| 8 | Which "easy wins" they had in mind on 2026-12-22, and whether one is still missing | [performance-fixes](../issues/performance-fixes.md) |
| 9 | Old `feature/` branches that can be deleted | [commits-and-branches](commits-and-branches.md) |

## Performance

| # | What | Where |
|---|---|---|
| 10 | What gives the main thread 3 to 6 ms more to do in the frames before a miss; the tick itself | [giant-ticks](../issues/giant-ticks.md) |
| 11 | The soldiers: that nobody reads a decision before the next tick is inferred; one who is deleted for good meanwhile is untested | [soldiers-apart](../changes/runtime/soldiers-apart.md) |
| 12 | One long frame at each checkpoint save | [checkpoint-stall](../issues/checkpoint-stall.md) |
| 13 | The tank battle on the Deck with the versions since 2026-12-31 | [deck-battle](../issues/deck-battle.md) |
| 14 | The drawing thread on the Deck: textures and vertices dearer, not explained; the recorder's pipelines | [drawing-thread](../issues/drawing-thread.md) |
| 15 | Between the SPU programs: copying, visits of the job manager | [spu-work-on-the-gpu](../issues/spu-work-on-the-gpu.md) |
| 16 | Animation jobs that the native program gives back, 6 in 100, about one a frame: what they cost is not measured | [data](data/cheaper-work-2026-12-31.txt), 7 |
| 17 | The main thread waits for the physics some 1 ms, 30 times a second; a step collected one frame later was never looked at | [deck-battle](../issues/deck-battle.md), [explosion-rays](../issues/explosion-rays.md) |
| 18 | 15 late pictures within five seconds of one run of the fight on the Deck (bd1-p), cause not known | [data](data/blood-meridian-2026-12-31.txt), 7 |
| 19 | PC, the bridge: four times in 48 s some ten frames in a row of 5.2 to 6.0 ms, without a thread of ours on that core | [data](data/bridge-2026-12-31.txt), line 36 |
| 20 | Main thread and draw lists side by side, now that there is less SPU work (parked) | [cpu-one-frame-ahead](../issues/cpu-one-frame-ahead.md) |
| 21 | What the Deck's shared memory allows | [deck-shared-memory](../issues/deck-shared-memory.md) |
| 22 | The card: the scene pass 27 % full; the lights' alpha | [gpu-underused](../issues/gpu-underused.md) |
| 23 | The card begins a frame 1 to 3 ms late now and then | [card-starts-late](../issues/card-starts-late.md) |
| 24 | Shadow casters whose shadow nobody sees; something large, near and fast behind the depth picture | [hidden-objects](../issues/hidden-objects.md) |
| 25 | The Deck's processor at 3.4 GHz all the time in some runs, 2.4 in others: why is not known | [data](data/skin-groups-2026-12-31.txt), line 44 |
| 26 | The queue thread on the other half of the main thread's core on the Deck (`--pin pair`): better in one run, to be repeated | [steam-deck](steam-deck.md) |

## Delay and pacing

| # | What | Where |
|---|---|---|
| 27 | The slow drift at 60: our cut of the mouse lags after a disturbance; the delay on the Deck | [input-latency](../issues/input-latency.md) |
| 28 | The presenting thread holds pictures back after a hitch or a switch | [presenter-holds-back](../issues/presenter-holds-back.md) |
| 29 | SteamOS: some repeated pictures a minute; a baseline before the update to 3.9.8; leads 4 to 8 | [deck-pacing](../issues/deck-pacing.md) |

## Tried by nobody yet

| # | What | Where |
|---|---|---|
| 30 | From upstream: the mouse in the tank and the exoskeleton and at mounted guns, a controller, ranks in Skirmish, CHARACTER DETAIL 300 in a battle with two frames ahead | [upstream-features](../changes/runtime/upstream-features.md) |
| 31 | Particles in every frame on the Deck: the picture itself | [data](data/bridge-main-thread-2027-01-01.txt), 14 |
| 32 | SOFT shadow edges: lamps by eye, a level with four maps. SHADOW SOFTENING DISTANCE does nothing without SOFT, and the menu does not say so (the user: wait) | [sharp-shadows](../changes/renderer/sharp-shadows.md) |
| 33 | Pieces of buildings at Korovis Dam above 100 % detail | [visibility-native](../changes/spurs/visibility-native.md) |
| 34 | Cards of AMD and Intel on Windows (one queue: our own limiter is right for them, RTSS is not; tried on the 4090 only); processors slower than the two machines here | [first-release](../issues/first-release.md) |

## Tools, tests, release

| # | What | Where |
|---|---|---|
| 35 | The next release: the suites that run the game's code (spurs, services) were not run for 0.2.0; the texts still say "a version to test"; the comparison page is not linked (the user's wish) | [first-release](../issues/first-release.md) |
| 36 | A recording that crashes the replay | [replay-crash](../issues/replay-crash.md) |
| 37 | Upstream's suite `longjmp` fails here, 100,000 of 100,000: whether for upstream too is not known | [building-and-tools](building-and-tools.md#tests) |
| 38 | K2XPC's frames in the time of an ETW trace | [medievil-tooling](../issues/medievil-tooling.md) |
| 39 | The dev scripts find the game by fixed names | [dev-game-paths](../issues/dev-game-paths.md) |

## Later

[graphics-beyond-the-console](../issues/graphics-beyond-the-console.md) (shadows that pop in), [upscaling](../issues/upscaling.md), [frame-generation](../issues/frame-generation.md), [graphics-mod-hooks](../issues/graphics-mod-hooks.md).
