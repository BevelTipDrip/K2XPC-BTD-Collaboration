# Making K2XPC faster: what was slow, what we changed, and how to repeat it

For the author of K2XPC, and for anybody who wants to check this work or do the same with another port. You need to
know roughly how K2XPC works. You do not need to know our notes: every row in the tables links to a page with the
details, the measurements and what went wrong on the way.

It describes this fork's current branch, [`feature/soldiers-apart`](https://github.com/BevelTipDrip/K2XPC-BTD-Collaboration/tree/feature/soldiers-apart), made from
upstream 1.1.2 with parts of 1.1.3 to 1.2.1. To just play it there are [releases](https://github.com/BevelTipDrip/K2XPC-BTD-Collaboration/releases) for Windows and Linux (the last is 0.3.0, of 2027-01-02).
Nearly every change has a switch, so each can be tried alone. The tables of changes are made from the change pages, so they are always current. The text around them is written by hand: most of it on
2026-12-26, looked through on 2027-01-02.

<!-- cards: count -->
**87 changes in use**, 15 built but not used, 2 replaced by something better, 10 tried and dropped, 8 for measuring. Last card changed: 2027-01-02.
<!-- end -->

Contents: [the result](#the-result) · [how a frame is made](#how-a-frame-is-made) · [what was wrong](#what-was-wrong) ·
[the changes](#the-changes) · [what did not work](#what-did-not-work) · [how to repeat this](#how-to-repeat-this) ·
[writing an SPU function in C++](#writing-an-spu-function-in-c) · [mistakes worth knowing](#mistakes-worth-knowing) ·
[what limits it now](#what-limits-it-now) ·
[try it](#try-it) · [taking pieces of it](#taking-pieces-of-it)

## The result

Measured on 2026-12-26: upstream 1.1.0 as it is → the same with our changes of that day, in frames per second. Much has come since, on both sides; this table was not measured again. "Second level" and "first level" are both
places in Corinth River, the first mission:

| | Average | 1 % low | 0.1 % low | Frame-to-frame change |
|---|---|---|---|---|
| Second level, standing | 115 → **237** | 86 → **203** | 80 → **186** | 4.5 → **1.4 ms** |
| Second level, moving the camera | 172 → **237** | 85 → **206** | 75 → **183** | 3.5 → **1.1 ms** |
| A little later at the same place, shooting | 226 → **237** | 152 → **216** | 133 → **205** | 2.6 → **0.8 ms** |
| **Six cores**, standing | 101 → **228** | 74 → **153** | 66 → **140** | 5.2 → **3.5 ms** |
| **Six cores**, moving the camera | 164 → **227** | 78 → **148** | 67 → **135** | 5.0 → **3.2 ms** |
| First level, towards the smoke | 131 → **237** | 97 → **217** | 90 → **197** | 4.2 → **0.8 ms** |

Ryzen 7 7800X3D, RTX 4090, 3840x2160, level of detail 200 %, 20 seconds a view, two runs each on eight cores and one on six ([data](data/result-2026-12-26.txt)).

**What these numbers do not say.** They come from one PC and two places in the game. "Six cores" is the same processor
with the game kept to six of its eight cores, not a real six-core machine. A limiter at 237 fps was on, so our numbers
near 237 are cut off there. We play it, but nobody has played the whole game with these changes. Since then the changes
were measured on a Steam Deck as well; what they bring there stands in the tables.

## How a frame is made

The PS3 has one main processor (the PPU), six small ones that the game may use (the SPUs), and the graphics chip. K2XPC
gives each of them threads. For one frame the work goes down this chain, and each step waits for the one before:

```mermaid
flowchart LR
  A[Main thread:<br>game logic] --> B[SPU: what can<br>the camera see?] --> C[SPU: draw list<br>of the geometry] --> D[SPU: lights,<br>shadows] --> E[Graphics thread:<br>PS3 commands<br>to Vulkan] --> F[Graphics card]
  A -. beside it .-> P[SPU: particles, ray casts,<br>skinning, sound]
  P -. must be done in time .-> C
```

When we began, the card was busy half of the time and the frames were uneven: 6 ms, then 18. **Nothing was too slow by
itself. Things waited for each other.** The game was made for 30 frames a second, with 33 ms for each. At 240 there are
4 ms, and a wait of 1 ms that nobody would have noticed on the console is a quarter of the frame.

## What was wrong

| Pattern | How it shows | Example |
|---|---|---|
| **A wait that need not be** | One thread stands still, the workers it waits for are busy with something else | The main thread waited 0.9 ms for 0.1 ms of work, which stood in line behind 500 particle jobs |
| **Work done too often** | The cost grows with the frame rate, but the game does not get better for it | 145 rays for the sound in every frame: 230 times a second instead of 30 |
| **One worker does it all** | The longest step runs on one core while the others are idle | The draw list of the geometry |
| **Translated SPU code** | The time goes into copying data and rearranging bytes, not into the calculation | Testing boxes against the camera, one at a time |
| **Work for what nobody sees** | Facing a wall costs as much as looking down a street | 93 % of the draws there were hidden |

## The changes

Lows are what 1 % (or 0.1 %) of the frames are slower than. "Frame-to-frame change" is how much a frame's time differs
from the one before; it is what one feels as stutter. Each number is from the day the change was made, with what was
there before it, so **the gains do not add up**: once one wait is gone, the next one shows. "SPU work" is the time of
all twelve workers together, so 12 ms of it can fit into 1 ms of a frame.

### Waits that need not be

<!-- cards: waits -->
| Change | What was wrong, and what we did | Measured | Switch |
|---|---|---|---|
| [aside-default](../changes/spurs/aside-default.md) | Upstream kept skinning away from the post effects by putting it beside the particles' ray casts, which the main thread waits for. The post effects are on the GPU now, so skinning can move back. | frame-to-frame change 3.55 → 2.16 ms; on six cores 1 % low 77 → 91 fps | `KZ_ASIDE=1` |
| [decals-first](../changes/runtime/decals-first.md) | The main thread waited 0.9 ms a frame for 0.1 ms of decal work that stood in line behind 500 particle jobs. While it waits, the decals' list goes first. | in December, with particles-before: frame 4.5 → 4.2 ms, 1 % low 170 → 182 fps; not measured alone since the rewrites | `KZ_DECALS_FIRST=1` |
| [lights-early](../changes/spurs/lights-early.md) | The engine began the lists for lights and shadows only when the geometry list was done, though they need nothing from it. Now they run beside it. | frame 6.8 → 6.2 ms | `KZ_LIGHTS_EARLY=1` |
| [newest-count](../changes/renderer/newest-count.md) | For each light the processor asks the graphics card how much of it can be seen. After a heavy tick it stood still until the answer came; now it takes the newest answer it has. | Firing a machine gun, without the extra frame of delay: 0.1 % low 129 to 174 and 123 to 151 fps, long frames 2.6 to 0.9 a second | always on |
| [physics-lock](../changes/spurs/physics-lock.md) | The physics' workers queue for their next job with numbered tickets. If one in the queue was interrupted by another program, everybody behind it waited. Now nobody draws a ticket before it is their turn. | Steam Deck with four busy programs beside the game: waits of the main thread for the physics over 4 ms halved, the longest 14 and 23 to 7 and 10 ms; without them nothing to see | `KZ_PHYSICS_LOCK=1` |
| [post-at-once](../changes/renderer/post-at-once.md) | At the end of every frame the processor waited until the graphics card had finished the picture, for post effects that the card itself now makes. Nothing on the processor's side needs it any more. | With present-thread: what moves is shown wrong by over 0.25 ms in 0.2 to 0.4 % of the frames, not in 27 to 39 %. The wait before the flip that is gone was 3.0 to 3.8 ms | `KZ_POST_AT_ONCE=1` |
| [present-thread](../changes/renderer/present-thread.md) | At a frame limit the thread that sends work to the graphics card slept in the limiter, and the work lay there. Now another thread presents and sleeps, and the next frame is made meanwhile. | At RTSS's 237: present calls 1 % / 0.1 % low 212 to 218 / 195 to 214, now 237 / 236 in every view; the game's steps uneven by 0.06 to 0.24 ms, now 0.01 | `KZ_PRESENT_THREAD=1`, `KZ_PRESENT_RESERVE=auto`, `KZ_BEAT=2 on Windows, 3 on Linux`, `KZ_LEAVE_OUT=2 on Linux`, `KZ_LEAD=auto on Linux` |
| [task-slots](../changes/spurs/task-slots.md) | The engine allows five tasks at once, because it had five SPUs for them. Here there are six workers, and the sixth sat idle while lights and shadows waited. | draw lists done after 2.64 ms, not 2.85 | `KZ_TASK_SLOTS=1` |
<!-- end -->

### Work done more often than the game needs

The rule here: the console did it 30 times a second, and the game was made for that. What moves on the screen still has
to move in every frame, so this only fits work behind the picture, or work that can be spread.

<!-- cards: often -->
| Change | What was wrong, and what we did | Measured | Switch |
|---|---|---|---|
| [card-watch](../changes/renderer/card-watch.md) | The thread that draws asked the card some 200 times a frame whether it was done, each time through the system. Now another thread waits for the card and writes down how far it is. | with probe-homes 0.13 of 2.33 ms a frame of the drawing thread (second level); asking was 7.5 % of its time | `KZ_CARD_WATCH=1 on Windows` |
| [draw-unchanged](../changes/renderer/draw-unchanged.md) | Each of some 3,500 draws a frame worked out its targets, its state and its textures from scratch, though they are mostly those of the draw before. Now what has not changed is used again. | 0.2 to 0.7 of 3.7 to 4.2 ms of the drawing thread at the bridge; 1 % / 0.1 % low on the screen 182 / 161 and 203 / 179 to 212 / 188 and 237 / 198 | `KZ_DRAW_SAME=1` |
| [list-start](../changes/spurs/list-start.md) | Three programs of ours still had the old program copied into place before they began, though they need only its tables. | not measured; estimate: some 0.45 ms a frame on the Steam Deck | always on |
| [loads-used](../changes/spurs/loads-used.md) | The lighting jobs read their large input where it lies. Afterwards it was copied all the same, 183 KB at a time, only to be written over at once. That copy is gone. | copied per frame: 43.9 → 26 MB; Steam Deck 52.8 → 56.7 fps (one run each) | always on |
| [probe-homes](../changes/renderer/probe-homes.md) | Each movement of the view changes the light probe of every object. Each new probe got a new place on the card, and every draw with it a new table of its textures. Now they take turns in fixed places, and the tables stay right. | 0.17 ms a frame of the drawing thread while the view turns (PC, second level), 0.49 with every probe new (a replay); Steam Deck at the bridge 0.57: one pair, to be confirmed | `KZ_PROBE_HOMES=1` |
| [quality-keep](../changes/spurs/quality-keep.md) | In every frame the game worked out anew how detailed each of some 1,200 objects should be. It nearly always comes to the same, so the answer is kept until something changes. | when it was built: the visibility step 11 to 22 % shorter, its long runs after a logic tick 9 to 17 %, exact in 21 million cases; the native visibility program has nothing left for it to save | always on |
| [reader-rests](../changes/renderer/reader-rests.md) | The thread that reads the game's drawing commands kept a core busy while it waited for the next thread, and looked at each setting one by one to see whether it had changed. Now it rests while it waits and looks at eight at a time. | the Steam Deck at the bridge: this thread 5.09 → 2.18 ms of processor time a frame (4.93 and 5.00 in two other runs without it); all threads 49.0 → 45.3: one pair, to be confirmed | `KZ_READER=3` |
| [script-refs](../changes/runtime/script-refs.md) | Each time an object disappeared, the game went through all objects of its script engine to clear the references to it. Now a small table leads straight to them. | A tick in which something is deleted: 4.3 to 3.6 ms on average; one search 576 us, the table 4 us. Nothing in ticks without a deletion | always on |
| [sound-rays](../changes/runtime/sound-rays.md) | To know what muffles each sound, the game casts some 145 rays through the level in every frame. Now as often as on the console, 30 times a second. | SPU work 38 → 31 ms a frame; six cores, moving the camera: 1 % low 144 → 159 fps | `KZ_SOUND_RAYS=33` |
| [tick-spread](../changes/runtime/tick-spread.md) | The game's logic runs 15 times a second, in four pieces that were spread over 67 ms on the console. At 240 fps they fell into frames right after one another. Now they are spread over the time until the next tick. | long frames 7.2 → 3.9 a second, 1 % low 178 → 188 fps | `KZ_TICK_SPREAD=16` |
<!-- end -->

### One worker doing it all

<!-- cards: split -->
| Change | What was wrong, and what we did | Measured | Switch |
|---|---|---|---|
| [list-halves](../changes/spurs/list-halves.md) | One worker wrote the whole draw list of the geometry, the longest step of the frame. Now up to four write a part each. The parts are linked by jumps, so the order of drawing stays the same. | frame 5.3 → 4.8 ms, 1 % low 149 → 164 fps | `KZ_LIST_HALVES=4` |
| [queue-stages](../changes/renderer/queue-stages.md) | One thread read the game's graphics commands and also recorded them for Vulkan. Now one reads and one records. | that thread's work 4.6 → 3.5 ms a frame; helps only where it is the limit | `KZ_QUEUE_STAGES=1` |
| [ray-split](../changes/spurs/ray-split.md) | A job could have hundreds of rays, and one worker cast them all while the main thread waited. Now idle workers take pieces of 32. | the main thread's wait in long frames 2.95 → 1.15 ms | `KZ_RAY_SPLIT=32` |
| [shadow-parts](../changes/spurs/shadow-parts.md) | The commands for the sun's shadows were written by one core and were the last thing a frame waited for. Now two or three cores each write a part of them. | With shared visibility, without a limit, 8 cores, two frames ahead: 1 % low 223 to 251 standing, 204 to 227 swinging, 211 to 235 fps shooting. One frame ahead: nothing | `KZ_SHADOW_PARTS=3` |
| [soldiers-apart](../changes/runtime/soldiers-apart.md) | 15 times a second the game thinks for all AI soldiers in one frame: what each sees, his new plan, carrying it out, walking. That was the frame after the busiest one. Now they wait until the frames that have room. | Steam Deck, the bridge at 90: 32 missed refreshes to 9 (two runs, in turns of 3 s) | `KZ_MIND_PIECES=8 on Windows, 2 on Linux`, `KZ_MIND_START=28` |
| [views-shared](../changes/spurs/views-shared.md) | Finding out what can be seen was done batch by batch on one core while others had nothing to do. Now idle cores take batches, and the results are put together in the old order. | The two long visibility runs of a frame 1.0 to 0.63 ms together, the chain of draw lists about 0.3 ms shorter; exact. With the shadow lists in parts and no frame limit the lows gain 23 to 28 fps on 8 cores | always on |
<!-- end -->

### SPU code written anew in C++

An SPU program can only reach its own 256 KB of memory, so the console had to copy everything in and out, and the
translated code still does. C++ can read the game's memory where it is, and use the wide registers of a PC processor.
[More on this below](#writing-an-spu-function-in-c).

<!-- cards: native -->
| Change | What was wrong, and what we did | Measured | Switch |
|---|---|---|---|
| [animation-native](../changes/spurs/animation-native.md) | The jobs that work out every figure's pose copied their data in and out and ran as translated SPU code. Now they are written in C++ and work where the data lies. | 63 → 11 us a job | `KZ_ANIM_NATIVE=1` |
| [collide-native](../changes/spurs/collide-native.md) | For each piece of debris the physics looks for the triangles of the level around it. That search, a byte code read one byte at a time, is now written in C++. | 1.9 → 0.4 us a search; with mesh-triangle the collision program 22 % less time, the wait for a physics step in an explosion 1.45 → 1.24 ms | `KZ_COLLIDE=1` |
| [decals-native](../changes/spurs/decals-native.md) | The marks that shots leave on walls are worked over in every frame; now by code of our own. | 8 to 11 → 2 to 3.5 us a job (on tape) | `KZ_DECALS_NATIVE=1` |
| [feeder-native](../changes/spurs/feeder-native.md) | One job hands out the 400 to 600 small jobs of each particle update, and every frame waits for it. It copied 4 MB in 10,000 pieces for that. | 880 → 107 us a run (on tape) | `KZ_FEEDER_NATIVE=1` |
| [forward-native](../changes/spurs/forward-native.md) | The list of transparent things to draw, made on the game's memory instead of copies. | 447 → 67 us a run (on tape) | `KZ_FORWARD_NATIVE=1` |
| [geometry-native](../changes/spurs/geometry-native.md) | The list of what to draw was made from 4 MB of data that was copied in and 2 MB copied out again, each frame. Now it is C++ that reads and writes where the data lies. | 3.3 → 0.4 ms a run (on tape) | `KZ_GEOMETRY_NATIVE=1` |
| [kdtree-native](../changes/spurs/kdtree-native.md) | Sounds, soldiers and falling things ask with rays, too, what is in their way. Answered on the game's memory, without copies; the search tree over the world is built so, too. | 199 → 47 us a run (on tape); PC, just after an explosion: 1 % low 219 → 256 fps (one run each) | `KZ_KDTREE_NATIVE=1` |
| [light-probes](../changes/spurs/light-probes.md) | The light that falls on moving objects, written in C++. The first function made with the framework from the start. | when it was built: 2.7 → 1.5 ms of worker time a frame, frames unchanged; now only for jobs that probes-native gives back | `KZ_LIGHT_PROBES=1` |
| [lights-list-native](../changes/spurs/lights-list-native.md) | The list of all lights of a picture was made by translated code on copies. It lies on the way that sets how long a frame takes. | 114 → 24 us a run (on tape) | `KZ_LIGHTS_NATIVE=1` |
| [list-transfers](../changes/spurs/list-transfers.md) | A shorter way for the memory transfers of the programs that write the draw lists. | 3 % of the geometry program when it was built; nothing since particles-before is off | always on |
| [mesh-triangle](../changes/spurs/mesh-triangle.md) | Collisions and all rays ask for the level's triangles one by one, and each was put together through a small store and up to six copies. It is read directly now. | 0.41 → 0.02 us a triangle in collisions, 0.30 → 0.02 and 0.53 → 0.04 in the rays; the world's rays 12 % less time | `KZ_TRIANGLES=1` |
| [mix-native](../changes/spurs/mix-native.md) | The mixer that puts music, speech and effects together, now code of our own. | 82 → 9 us a mix (on tape) | `KZ_MIX_NATIVE=1` |
| [mp3-native](../changes/spurs/mp3-native.md) | Music and speech are MP3. Unpacking them was a tenth of all the work beside the main program on a Steam Deck; now it is code of our own. | 279 → 9 us a frame of sound, surround 481 → 21 us (on tape) | `KZ_MP3_NATIVE=1` |
| [native-functions](../changes/spurs/native-functions.md) | A small framework: write a function of an SPU program in C++, and let the game run it beside the original and compare the results. | what the next ones are built with | always on |
| [native-manager](../changes/spurs/native-manager.md) | The game's job manager copied program and data of every job into a small memory first. Nearly all jobs are done natively now and need none of that. They are taken straight from the list. | 62 of 100 jobs without the translated manager; the managers on the PC 0.47 → 0.26 ms a frame, on the Steam Deck 3.4 → 2.1 (one pair, to be confirmed) | `KZ_MANAGER_NATIVE=1` |
| [particle-groups](../changes/spurs/particle-groups.md) | The particles were moved in some 770 tiny jobs a frame, and going from one job to the next took longer than most of the jobs. Now sixteen of them are done in one go. | PC at 60: 631 → 142 runs, SPU work with its job managers 5.1 → 3.6 ms a frame (one run each); Steam Deck 22.1 → 17.7 (one pair, to be confirmed) | `KZ_PARTICLE_GROUPS=3` |
| [particle-update](../changes/spurs/particle-update.md) | Every particle system is moved on by a job that copied up to 9 KB in for a few particles, half of the time for none. Now it is C++ that works where the data lies. | 5.1 → 0.8 us a job; nothing is given back any more (131,000 in two minutes before) | `KZ_UPDATE_NATIVE=1` |
| [particle-vertex](../changes/runtime/particle-vertex.md) | The function that lights and packs each corner of each particle, written in C++. | when it was built: 26 → 17 us a job, 1 % low at the screen 186 → 199 fps, before the limiter unchanged; now only for jobs that vertices-native gives back | `KZ_PARTICLE_VERTEX=1` |
| [physics-native](../changes/spurs/physics-native.md) | What falls, flies and collides is worked out by two programs that the main thread waits for. Their common part is done in C++ now; in an explosion the wait is shorter. | collisions 255 → 131 us a run (on tape); Steam Deck, an explosion: 3.0 → 1.6 ms a frame, 2 → 0 missed refreshes (one pair, to be confirmed) | `KZ_COLLIDE_WHOLE=1`, `KZ_INTEGRATE_NATIVE=1` |
| [probes-native](../changes/spurs/probes-native.md) | Some 540 tiny jobs a frame work out how light falls on objects; starting them costs about as much as the work. | 1.7 → 0.25 ms a frame, 511 → 112 jobs | `KZ_PROBES_NATIVE=2` |
| [raycast-native](../changes/spurs/raycast-native.md) | Every spark asks with a ray what it would hit. The whole job is done on the game's memory, without copies. | 82 → 18 us a job; on the Steam Deck an explosion at 60 fps: 50 missed refreshes → 2 | `KZ_RAYCAST_NATIVE=1` |
| [rays-native](../changes/spurs/rays-native.md) | Every spark looks with a ray whether it hits something, ten times as many in an explosion. The search through the level and through each shape is now written in C++. | when it was built: 20 → 8 us a ray; an explosion on eight cores: 1 % low 145 to 167 → 219 fps, on six cores 101 → 157; now only for jobs that raycast-native gives back | `KZ_RAYS_NATIVE=1` |
| [rays-physics](../changes/spurs/rays-physics.md) | The rays of the sounds, of the game's logic and of the physics run through a second copy of the particles' ray cast. That copy is now done in C++ too. | when it was built: 25 → 11 us a ray, on six cores the second level's 1 % low 157 → 162 and 154 → 161 fps; now only for jobs that kdtree-native gives back | `KZ_PHYSICS_RAYS=1` |
| [reverb-native](../changes/spurs/reverb-native.md) | The reverb copied a piece of each delay line in and out for every 5 ms of sound. Now it works where the lines lie in memory. | 80 → 7.5 us a job | `KZ_REVERB_NATIVE=1` |
| [schedule-native](../changes/spurs/schedule-native.md) | A small program looks through everything that is to be seen and says which lists are made next. It copied each thing whole to look at two words of it. | 70 → 8 us a run (on tape) | `KZ_SCHEDULE_NATIVE=1` |
| [shadows-native](../changes/spurs/shadows-native.md) | The lists of what casts shadows, made on the game's memory instead of copies. | 162 → 24 us a run (on tape) | `KZ_SHADOWS_NATIVE=1` |
| [skin-groups](../changes/spurs/skin-groups.md) | Getting a body's bones ready was 70 small jobs a frame, each with 18 KB copied first and a trip through the job manager. Now one job reads where the data lies and does the next ones on the list as well. | PC at 60: skinning jobs 0.26 → 0.09 ms a frame, with the job managers 3.6 → 3.1 to 3.3 in all (three runs); Steam Deck 13.4 → 12.8 (one pair, to be confirmed) | `KZ_SKIN_GROUPS=16` |
| [spu-clear](../changes/spurs/spu-clear.md) | Each particle job cleared 52 KB of its memory 16 bytes at a time. The translator now knows such a loop and does it at once. | 17.3 → 14.6 us a job | always on |
| [synth-native](../changes/spurs/synth-native.md) | Every sound that plays was unpacked, filtered and mixed by translated SPU code on copies. Now it is C++ that reads the samples where they lie. | 60 → 6 us a job | `KZ_SYNTH_NATIVE=1` |
| [vertices-native](../changes/spurs/vertices-native.md) | The corners of each particle on the screen, worked out where the data lies. | 14 → 1.6 us a job (on tape) | `KZ_VERTICES_NATIVE=1` |
| [visibility-native](../changes/spurs/visibility-native.md) | In every frame it is worked out anew which things of the level can be seen. That is done on the game's memory now, without copies. | 151 → 62 us a run on tape; Steam Deck: 4.2 → 2.1 ms a frame (one run without, two with: to be confirmed in cycles) | `KZ_VISIBILITY_NATIVE=1` |
| [visible-native](../changes/spurs/visible-native.md) | The program that decides what the camera can see tested boxes one at a time. In C++ it tests eight planes at once. | when it was built: 1.94 → 0.93 ms a frame, 1 % low with a moving camera 153 → 163 fps; now only for runs that visibility-native gives back | `KZ_VISIBLE=1` |
<!-- end -->

### Work for what nobody sees

<!-- cards: hidden -->
| Change | What was wrong, and what we did | Measured | Switch |
|---|---|---|---|
| [hzb](../changes/renderer/hzb.md) | The game does not skip what stands behind a wall in the same area. Now each object is tested against the depth picture of two to three frames ago, before its commands are written. | facing a wall: 1 % low 169 → 216 fps | `KZ_HZB=1` |
<!-- end -->

### Both sides waiting for each other

<!-- cards: ahead -->
| Change | What was wrong, and what we did | Measured | Switch |
|---|---|---|---|
| [ahead-auto](../changes/renderer/ahead-auto.md) | On a full Steam Deck at 80 Hz some pictures came a refresh late. AUTO now keeps one more frame in hand while the graphics chip is nearly full, and lets it go when there is room again. | Steam Deck, the way to the bridge at 80 Hz: 133 missed refreshes without it (one run), 23, 55 and 29 with it: to be confirmed | `KZ_AHEAD_TIGHT=70 on Linux` |
| [even-clock](../changes/runtime/even-clock.md) | When frames are shown evenly, the game's time has to go on just as evenly, or what moves does so unevenly on an even picture. After a hitch that clock could get ahead of the real time and then step back. | - | always on |
| [frames-ahead](../changes/renderer/frames-ahead.md) | The game waited until the graphics side had finished the frame before. With one frame more between them, a slow frame on one side no longer stops the other. Costs up to one frame of delay. | 1 % low 187 → 213 fps in a light view, 143 → 151 in a heavy one | `KZ_FRAMES_AHEAD=auto on Windows` |
| [mouse-cut](../changes/runtime/mouse-cut.md) | Pans juddered on even pictures, because each showed whatever mouse movement had arrived when the game asked. Now every picture gets the movement of exactly one frame's time. | a steady pan at 237: pictures off by over 1 ms of movement 22.9 % → 0.1 %, worst 1 % 5.5 → 1.2 pixels; the hand 1.3 ms older, 3.2 where the card is full | `KZ_MOUSE_CUT=1`, `KZ_MOUSE_READER=2 on Windows` |
| [skin-card](../changes/renderer/skin-card.md) | Figures that move with bones were worked out by the processor, written to memory and copied to the graphics card. Now the card does it itself, right before it draws them. | PC, at the bridge: 1 % / 0.1 % low 177 / 157 → 198 / 177, the drawing thread 4.22 → 3.73 ms a frame, 8.1 → 0.8 MB of vertices copied | `KZ_SKIN_CARD=1` |
<!-- end -->

### The renderer

<!-- cards: renderer -->
| Change | What was wrong, and what we did | Measured | Switch |
|---|---|---|---|
| [draw-records](../changes/renderer/draw-records.md) | For every draw the recorder told the driver anew where that draw's numbers lie. Now they are one big table, and the draw brings its place in it. Draws that differ in nothing else, as most of those into the shadow maps, go to the driver as one. | Steam Deck: 65 % fewer calls; recorder 1.28 → 1.16 us a draw in a replay, by turns; in the game 1.01 → 0.88 (one pair, to be confirmed). PC none | `KZ_DRAW_RECORDS=3 on Linux` |
| [early-block-labels](../changes/renderer/early-block-labels.md) | Give frame memory back to the game a little sooner. | PC: the wait for a free block 1.17 → 0.13 ms a frame; Steam Deck: two pairs, 85 and 180 missed refreshes to 38 and 39, to be confirmed in turns within one run | `KZ_EARLY_BLOCKS=2` |
| [fewer-batches](../changes/renderer/fewer-batches.md) | The game's commands went to the graphics card in some thirty small parcels a frame, and at each border the card ran empty. Now they go in a few large ones, and the card has something to do all the time. | 4K, MSAA 4x, heavy view, uncapped: 260 to 287 frames a second, 0.1 % low 242 to 255; the card draws 429 W instead of 395 | `KZ_PIECE=100000`, `KZ_PASS_ONCE=1` |
| [index-keep](../changes/renderer/index-keep.md) | The lists that say which corners make which triangle never change, but in every frame all 1.8 million of them were read, converted and sent to the card again. Now the finished lists stay on the card. | with vertex-keep, moving the camera: 1 % low 179 → 205 fps; shooting: 174 → 195 fps; on six cores better while shooting, 5 % worse while moving | `KZ_INDEX_KEEP=1` |
| [less-converting](../changes/renderer/less-converting.md) | The game reads its own pictures in ways a PC card cannot, so they are turned into another form first. Four of these detours were avoidable: a whole shadow map turned over and back for a small part of it, and the lit picture turned over, copied and turned back for one draw of the colour grading. | a replay at 4K, MSAA 4x: 0.27 ms less of 5.19, then 0.85 of 6.08; at VRR 237 the card 79 → 71 % busy; the picture the same to the pixel | `KZ_DEPTH_STRAIGHT=1`, `KZ_HALVES_FOUR=1`, `KZ_GRADING_FOUR=1`, `KZ_SCENE_NEW=1` |
| [memory-ahead](../changes/renderer/memory-ahead.md) | Whenever something new came into view, the port asked the driver for more memory in the middle of a frame, which takes the Steam Deck half a frame. Now it asks before it needs it. | Steam Deck: the missed refresh at every new 64 MB of textures is gone (7 to 10 ms each) | `KZ_MEMORY_AHEAD=1` |
| [program-table](../changes/renderer/program-table.md) | Two hash maps of shader programs doubled in size in the middle of a draw. Now a table of fixed size. | the longest frame 20 → 8 ms (with sets-spread) | always on |
| [sets-spread](../changes/renderer/sets-spread.md) | When texture sets ran out, all 16,384 were searched at once. Now a few at a time, oldest first. | no more stalls of 1.1 ms while the camera moves | always on |
| [small-textures](../changes/renderer/small-textures.md) | Hundreds of tiny textures (light probes) were made anew in every frame. They now share large images and are recognised by their contents. | average 148 → 161 fps, 1 % low 122 → 134 in a heavy view | always on |
| [textures-stay](../changes/renderer/textures-stay.md) | Textures were dropped after 800 batches, which is 0.2 s at 200 fps, and loaded again soon after. Now they stay for 20 seconds. | not measured alone | always on |
| [vertex-keep](../changes/renderer/vertex-keep.md) | The level's geometry never changes but was sent to the card in every frame. With this it stays there. | nothing in light views; in heavy ones, on top of index-keep: 1 % low 196 → 205 fps, the card 3.4 → 3.1 ms a frame | `KZ_VERTEX_KEEP=2` |
| [vertex-vram](../changes/renderer/vertex-vram.md) | Vertices written straight into video memory. | the card 2.8 → 2.4 ms a frame; shooting: 1 % low 179 → 200 fps | `KZ_VERTEX_VRAM=1 on Windows` |
<!-- end -->

### What the port itself cost

<!-- cards: port -->
| Change | What was wrong, and what we did | Measured | Switch |
|---|---|---|---|
| [f9-recorder](../changes/renderer/f9-recorder.md) | The recorder for bug reports followed every graphics command, for every player, in case somebody presses F9. Now it copies the state when a recording starts. | 0.76 ms a frame | always on |
| [idle-looks](../changes/spurs/idle-looks.md) | A worker that has nothing to do looks for new work a while before it goes to sleep. On a processor with few cores, as in the Steam Deck, the others need that time more, so it looks a tenth as long there. | Steam Deck: SPU work 19.3 → 18.6 ms a frame, all threads 128 to 130 → 125.5 million cycles (one run with it, to be confirmed) | always on |
| [less-spinning](../changes/present/less-spinning.md) | The thread that hands over the pictures looked at the clock without a break for the last 1.2 ms of every frame. On the Steam Deck, where everything shares 15 watts, that was 1.7 ms of processor time a frame for nothing. Now it sleeps nearly to the end. | Steam Deck: 0.16 → 0.09 cores; pictures handed over late 33 → 1 of 6,000 (one run each) | on one system |
| [log-memory](../changes/runtime/log-memory.md) | Each log line was written to the disk while the game waited. Now lines stay in memory until the game ends. | 242 us a line → 0.4 | always on |
| [main-waits](../changes/runtime/main-waits.md) | The mouse code asked Windows for every address whether it is valid. Now it remembers. | about 0.45 ms of each logic tick | always on |
| [menu-cap](../changes/runtime/menu-cap.md) | Menus and loading screens ran at up to 1,100 frames a second with nothing to show for it. They have a limit of 60 of their own now; in play the chosen frame rate is back at once. | menus: 1,100 → 60 frames a second; loading takes as long as before (5.8 s) | `KZ_MENU_FPS=60` |
| [queue-drain](../changes/runtime/queue-drain.md) | At a fixed frame rate one finished frame stayed in the line for good, and every picture came a whole frame late. Now each frame waits for the beat that is really its own. | from the hand to the screen, PC: 51 → 35 ms at 60, 28 → 20 at 120; CUSTOM 237 about 18 → 13 | `KZ_QUEUE_DRAIN=1` |
| [regflow-interrupts](../changes/spurs/regflow-interrupts.md) | The engine's SPU programs switch interrupts off and on around each transfer. Every time, up to 120 registers were stored for a handler that hardly ever runs. | the particles' update 13 to 16 % less time, their feeder 31 %; all SPU work 3 % less standing, 6 % in motion; six cores 1 % low some 4 fps higher | always on |
| [regflow-tail-calls](../changes/spurs/regflow-tail-calls.md) | The physics stored all 128 registers of an SPU at every call and read dozens back. The translator could avoid that already, but one kind of jump had switched it off. | elf01 21 % less time (265 → 210 ms in an explosion), the wait for a physics step 1.24 → 1.05 ms; six cores: nothing measurable on top | always on |
| [screen-rate](../changes/runtime/screen-rate.md) | On the Steam Deck the screen's rate is a slider. When it is not exactly the game's 60, or has been changed four times, game and screen drift against each other, and the picture turns uneven for a while, again and again. Now the game goes along with the screen. | on a pretended screen 60.003 a second instead of 59.940 after the fourth change; on the Deck with one change no different from before | `KZ_ARRIVE=auto on Linux` |
| [upstream-features](../changes/runtime/upstream-features.md) | Features of the original project, taken over into ours: the mouse in vehicles and at mounted guns, aiming that goes with the zoom, no head bob, vibration strength, finer soldiers, ranks in Skirmish. | features, not speed | always on |
<!-- end -->

### Building the game code

<!-- cards: build -->
| Change | What was wrong, and what we did | Measured | Switch |
|---|---|---|---|
| [game-stamp-pycache](../changes/launcher/game-stamp-pycache.md) | The launcher asked to build the game code again although nothing had changed: files that Python writes were part of the check. | one needless rebuild less for each new package | always on |
| [release-defaults](../changes/launcher/release-defaults.md) | Everything measured so far is off unless a switch is set. In the version for others it is on by itself. | nothing by itself: it carries the others to people who set no switches | always on |
<!-- end -->

## Worked, and replaced by something better

<!-- cards: replaced -->
| Change | What was wrong, and what we did | Measured | Replaced by |
|---|---|---|---|
| [particle-feeders](../changes/spurs/particle-feeders.md) | One program went through all particle systems and handed out their jobs. It became the slowest link, so two did it, half each. Written anew in C++ one is enough, and it is one again. | before the native one: frame 5.9 → 5.3 ms, 1 % low 135 → 142 fps; with that one nothing | [feeder-native](../changes/spurs/feeder-native.md) |
| [skin-native](../changes/spurs/skin-native.md) | Skinning (bones moving the characters' vertices), written in C++ inside the old program. A whole job of our own does it now (skin-groups), and the graphics card makes the vertices (skin-card). | it worked: 5.7 → 1.8 ms of worker time a frame, frames evener, not shorter; replaced | [skin-groups](../changes/spurs/skin-groups.md) |
<!-- end -->

## What did not work

Built, tested, and not used. Before you try one of these again, read its page.

<!-- cards: dropped -->
| Change | What was wrong, and what we did | Measured |
|---|---|---|
| [copies-later](../changes/renderer/copies-later.md) | Before each signal to the game, the thread that draws copied all vertices it had put off. Nearly all signals wait for the card anyway, and by then another thread has made the copies. | 0.1 ms a frame of the drawing thread, not the 0.57 hoped for; lows unchanged |
| [frame-ahead](../changes/spurs/frame-ahead.md) | Begin the next frame while the draw lists of this one are still being written. | none: it crashed, and the frames were no shorter, as all workers were busy anyway |
| [game-arch](../changes/launcher/game-arch.md) | Build the game code for processors with AVX-512. | none in the frames, though some programs need up to 45 % fewer cycles: no frame waits for them |
| [main-core](../changes/runtime/main-core.md) | A core of its own for the main thread, which shares one with SPU work almost half of the time. | none: the main thread gains 0.22 ms, but the workers lose a core, and the 0.1 % low falls by 12 fps |
| [particles-late](../changes/spurs/particles-late.md) | Begin the draw lists without waiting for the particles, with no copy of the old state. | none: all smoke flashed, as half of the state was old and half new. particles-before is what came of it |
| [physics-awake](../changes/spurs/physics-awake.md) | The physics' workers fall asleep between short jobs. Keeping them awake changed nothing: the next job was not there any sooner. | none: the wait for a physics step 1.18 and 1.31 ms without it, 1.21 and 1.31 with it |
| [physics-tasks](../changes/spurs/physics-tasks.md) | The physics works on four processors because the console had no more to give. With six, the frames of an explosion got worse, not better. | none: the wait 1.45 → 1.33 ms, but four to five long frames in an explosion instead of none or one |
| [spu-numbers](../changes/tooling/spu-numbers.md) | Let translated SPU code keep addresses and flags as plain numbers, not in vector registers. | none: the compiler does it by itself already, and one version was 17 % slower |
| [tick-watch](../changes/spurs/tick-watch.md) | One worker stays awake while the game's logic runs, for its animation jobs. | none: 0.1 ms of a tick, nothing in the lows |
| [wake-few](../changes/spurs/wake-few.md) | Wake one worker for a job instead of all of them. | none: 103 threads woken a frame instead of 453, and the frames no evener. The workers slept because the frame was long, not the other way round |
<!-- end -->

These work, but are not on by themselves: an option of the menu, or the gain was too small or was never shown:

<!-- cards: unused -->
| Change | What was wrong, and what we did | Measured |
|---|---|---|
| [custom-cap](../changes/renderer/custom-cap.md) | Players can type their own frame rate cap in the launcher, such as 59.997. A picture that comes late is shown at once, and the beat catches up in small steps, so it suits screens with and without a variable refresh. | held: as even as a fixed rate (Steam Deck at 60: 60.0, 0.0 % of the pictures off by over 2 ms). Too heavy a cap, in a model: 1 % low 155 → 190 |
| [input-wait](../changes/runtime/input-wait.md) | At a frame rate cap the game waits as long as it can before it reads the mouse, so that the picture shows a younger movement. That leaves almost no time for anything unforeseen. The player can now choose how much is kept, or have no wait at all. | PC at 60 and 120: no late picture with any of the four settings; Steam Deck, 87 s: 8 missed refreshes with 4 ms to spare, 18 as it was (one run each, to be confirmed) |
| [more-shaders](../changes/renderer/more-shaders.md) | The first time something is drawn whose shader is not on the prepared list, the game stands still until it is made. 64 that were missing are on the list now. | stress route, fresh cache: 3 shaders made while playing in place of 16; in the user's own session such waits were 243 ms, the longest frame 168 |
| [occlusion-old-counts](../changes/renderer/occlusion-old-counts.md) | The card stopped about eight times a frame to decide by a pixel count whether a light is drawn. With this it uses the counts of two frames ago, or draws the light anyway. | none shown |
| [particles-before](../changes/runtime/particles-before.md) | The draw lists waited until this frame's particles were worked out. Now they show the previous state, from a copy of just the bytes that the update overwrites. | nothing alone (the same wait was hidden behind the decals'); on the Deck it costs 5 % of the processor work: off since 2027-01-01 |
| [particles-half](../changes/spurs/particles-half.md) | The particles were worked out in every frame. Now an update starts in every second one, with the time of both, and has two frames to finish, so the work is spread evenly. | SPU work 27 → 20 ms a frame; on six cores 1 % low 118 → 149 fps; nothing any more after the rewrites: off since 2027-01-01 |
| [physics-first](../changes/spurs/physics-first.md) | In the physics step the main thread waits for Havok's jobs and ray casts while other jobs are ahead of them in line. Now they go first. | 3 fps when it was built; with everything else in it costs 11 to 15 fps of the 1 % low, so it is off again |
| [plain-jump](../changes/runtime/plain-jump.md) | Switching from one game object to the next unwound the whole stack. Now it only sets the registers. | 0.1 ms of a logic tick at most |
| [present-mode](../changes/renderer/present-mode.md) | A finished picture can replace one that is still waiting for the screen (MAILBOX), or each waits for a refresh of its own (FIFO). The first is younger, the second never throws a picture away. The player can now try both. | not measured on the Deck; on the PC at 120 FIFO lets G-Sync follow: 21.3 ms from hand to screen against 23.6, as even as before |
| [ray-memory](../changes/spurs/ray-memory.md) | Every particle asked the world what it hits in every frame: 230 times a second instead of the console's 30. Now it asks about every 33 ms; in between, the surface it hit last or one longer ray answers. | with translated ray casts about 64 % fewer rays, SPU work 49 → 42 ms a frame; with native ones none, off since 31 December |
| [ring-vram](../changes/renderer/ring-vram.md) | Index and constant data written straight into video memory. | none proven: one launch, within what one run differs in itself |
| [shadow-small](../changes/spurs/shadow-small.md) | The console leaves out the shadow of everything that looks small, from one frame to the next. At 4K one sees it. The limit can be set lower now. | a tenth of the limit: 44 and 32 % more things with a shadow in two views; 1 % low 217 → 211 and 199 → 185 fps (one run each) |
| [sharp-shadows](../changes/renderer/sharp-shadows.md) | The game looks at a few places of its shadow map a fixed way apart, so edges stand there several times or in steps. SOFT looks at many: sharp at the feet, softer farther away; only close by, to the middle, or everywhere. | looks, not speed |
| [sounds-in-turns](../changes/runtime/sounds-in-turns.md) | For every sound that can be heard the game works out volume, muffling and direction anew in every frame, on the console 30 times a second. At 90 frames that is three times the work for nothing one hears. Now each sound has its turn 30 times a second. | 63 % of the sounds' updates left out; their time on the PC 0.11 → 0.02 ms a frame, on the Deck 0.65 → 0.31 (one pair, to be confirmed); nothing to see in the missed refreshes |
| [steady-clock](../changes/launcher/steady-clock.md) | On the Steam Deck the port can hold the graphics chip at the clock that is right for 30 frames a second. At 60 it needs more now and then; now the clock can be chosen, and in our version the chip's own control is left alone. | Steam Deck at 60 while shooting, frames off by over 2 ms: 16.1 % at 1,000 MHz, 20.9 automatic, 10.7 at 1,300 (one run each, to be confirmed) |
<!-- end -->

## How to repeat this

This is the way we ended up working, after some detours.

1. **Fix one place in the game, and measure what you feel.** Use a save, the same view, 30 seconds or more. Look at the
   1 % and 0.1 % lows, the frame-to-frame change and the longest frame. The average hides stutter. If a limiter is on,
   measure before it, or it hides everything that is faster than its limit.
2. **Record who waits for whom, not who is busy.** A thread that looks busy may be spinning in a loop, waiting. We
   record every wait, every SPU job and every transfer with its cause ([wait-audit](../changes/tooling/wait-audit.md)),
   in memory, and write it out when the game ends: writing during the game makes stutter of its own.
3. **Compare long frames with ordinary ones.** What is in the long ones that the others do not have? That is the thing
   to fix, and it is often not the thing that takes the most time in total.
4. **Ask what the fix could gain at most, before you build it.** Turn the work off and look. With no particle updates at
   all, the 1 % low on six cores went from 122 to 217 fps (some of it because less was drawn), so a better particle
   update was worth building. With no shadow casters at all, one view gained nothing and the other 12 fps, so we never
   built shadow culling.
5. **One change, one switch.** Then you can compare on the same build, and find out which change broke something.
6. **When you replace something, run the old one beside it.** In the running game, on real data, thousands of times.
   Test suites did not cover most of what we changed.
7. **Test where it hurts.** A change that helped standing still made shooting worse, and only a run while shooting
   showed it. Fewer cores show what a fast processor hides.
8. **Force rare failures.** A crash in one of 100 runs is not fixed because the next ten runs are fine. Make its cause
   happen on purpose, many times.
9. **Write down what did not work, and why.** It is half of what we know.

The tools, all in [`tools/`](../tools) of this branch. Each explains itself at the top of its file:

| Tool | What for |
|---|---|
| `k2xauto.py` | Starts the game, loads the save, turns the view, measures, quits. One run or an A/B |
| `k2xplay.py` | You play; the lows for every 15 seconds come when you quit |
| `k2xpath.py`, `k2xchain.py` | Which step the frame was waiting for, all the way through a frame |
| `k2xhot.py`, `k2xwhere.py` | Where one SPU program or the main thread spends its time: the game's own work, or what the translation adds |
| `k2xphase.py` | Do the long frames come with the game's logic? |
| `k2xheavy.py` | While the camera moves: what do the longest frames wait for? |
| `k2xflash.py` | Is something flashing or missing? Compares the number of draws from frame to frame |

<!-- cards: tools -->
| Change | What was wrong, and what we did | Measured |
|---|---|---|
| [coroutine-wait](../changes/runtime/coroutine-wait.md) | Shows when the main thread stands still in the update of the game's objects, which looks like work to a profiler. | - (what it measured: 0.19 ms of waiting in a tick) |
| [draws-seen](../changes/tooling/draws-seen.md) | Draws the scene a second time and counts how much of each object can be seen. | facing a wall, 93 % of the draws were hidden: the reason for hzb |
| [frame-transfers](../changes/tooling/frame-transfers.md) | One line for each frame: what was sent to the card, and what was waited for. | - |
| [job-tapes](../changes/spurs/job-tapes.md) | Records real SPU jobs from the game and runs them again without it, first as translated and then rewritten: are the results the same, and how long does each take. | - |
| [particle-rays](../changes/spurs/particle-rays.md) | A test: all rays of the particles hit nothing, at no cost. Shows what the best possible fix could gain, before one is built. | frame 6.3 → 5.4 ms in a heavy view: worth building ray-memory |
| [player-build](../changes/tooling/player-build.md) | A build for players in which the tools for development do not exist at all, not even switched off. | 1 to 3 % less time per draw in a replay, about 0.1 ms in a heavy frame; no difference in the game |
| [task-footprint](../changes/tooling/task-footprint.md) | Records which memory each step of the frame reads and writes, to prove that two steps may run side by side. | the proof behind lights-early |
| [wait-audit](../changes/tooling/wait-audit.md) | Records every wait, every SPU job and every transfer, with its cause and its thread. Most of what is on this page was found with it. | - |
<!-- end -->

## Writing an SPU function in C++

[native-functions](../changes/spurs/native-functions.md) is a small framework for this, and nothing in it is about
Killzone 2. In short:

1. **Find the function.** `KZ_SPU_STACKS` samples a program, `k2xhot.py` shows its hottest places. A good one is small, is
   called often, and calculates. A bad one jumps from byte to byte, like the collision code of the ray casts.
2. **Read its code** in `generated/spu`: each line has the original instruction beside it. What comes in, what goes out?
3. **Nothing in the game code has to change**: the translated function is replaced when the game code is loaded. Only a very small
   one cannot be, as the compiler has built it into its callers; `runtime/src/native.h` says how to find out.
4. **Write it and register it:**

   ```cpp
   bool f(native::Call& a) { /* a.word(3), a.vec(4): the arguments; a.at(address): the program's memory */ return true; }
   static const native::Add mine({ "wws05", 0x4C98, "KZ_LIGHT_PROBES", "light picture", f, results });
   ```

5. **Let the game check it.** With `KZ_NATIVE_CHECK=50`, every 50th call runs twice, yours and the original. The log says
   how many differ, how long each took, and what else the original writes that you may have missed.

Three functions done this way were compared 2.1 million times without a wrong result, and are 4 to 10 times faster. That
does not make every frame shorter: if nothing waits for the program, only the processor gets some rest. It counts more
on fewer cores.

**Whole programs came after that (since 2026-12-28), and they bring more:** nothing is copied in and out any more. They are written the same way and checked without the game, on recorded jobs
([how](spu-rewrite.md)).

## Mistakes worth knowing

- **Two waits that end together hide each other.** We removed one, saw no gain, and threw the change away. The second
  one took its place. With both gone, the frame was 0.3 ms shorter
  ([particles-before](../changes/runtime/particles-before.md)).
- **Building before counting.** We were about to give the drawing thread helpers. A simple count first: 99.7 % of the
  indices it converted were the same as a frame before. Leaving that out was simpler, and enough
  ([index-keep](../changes/renderer/index-keep.md)).
- **A gain that was too good.** Frames got faster because all the smoke was missing. Compare the number of draws, and
  look at the picture.
- **Cause and effect, the wrong way round.** Workers were woken 390 times in long frames and 16 times in short ones, so
  we stopped waking them. The frames stayed as long: they were not long because of the waking
  ([wake-few](../changes/spurs/wake-few.md)).
- **A fallback nobody counted.** When memory was short, the geometry went back to one worker. The log said so ten times
  and then stopped, so we took it for a detail of loading. It made the longest frames while shooting
  ([list-halves](../changes/spurs/list-halves.md)).
- **The measuring tool made the problem.** Two threads stood still together, twice a second, and we had a fine theory for
  it. It only happened while our own recorder wrote down every job. Check a finding with the recorder off
  ([wait-audit](../changes/tooling/wait-audit.md)).
- **Runs that were too short.** Two pairs of runs of 12 seconds showed a clear gain from AVX-512. At 35 seconds it was
  gone: the physics had just been busier in some of them ([game-arch](../changes/launcher/game-arch.md)).

## What limits it now

**On the PC above, hardly anything at 237 fps** (release 0.2.0, 2027-01-01, one run each): in all six test scenes the 1 % low is 237.0, the 0.1 % low 229 to 237, and no frame takes over 5 ms
([data](data/release-0.2.0-2027-01-01.txt), 2).

**On a Steam Deck at 90 Hz the processor.** It and the graphics chip share 15 watts, and in a battle they need all of them. So every thread's work counts there, not only the longest chain: what the processor saves, the
graphics chip gets as clock. In one measured run 94 % of the frames over 20 ms had the game's own logic in them, which runs 15 times a second ([data](data/bridge-main-thread-2027-01-01.txt), 5).

What stood here on 2026-12-26, for the PC: standing still, the longest frames are those in which the game's own logic runs. While the camera moves over a wide view,
they are the ones with some 2,500 draws, and no single part is to blame any more: the drawing thread has 0.9 of 5.3 ms to
spare, and the main thread waits 1.8 ms for the draw lists. The average is at the limiter in every view we measure on
eight cores. On six cores the SPU workers set the pace, so everything that saves SPU work counts there
([data](data/index-keep-2026-12-26.txt)).

## Try it

The simplest way is a [release](https://github.com/BevelTipDrip/K2XPC-BTD-Collaboration/releases). To build it yourself: the branch named at the top, the package as upstream's `tools/package/make_package.sh` makes it, and the
game code from your own copy of the game once.

**In a package everything below is on by itself; nobody has to set anything.** The list is the program's own table (`runtime/src/defaults.cpp`). `KZ_DEFAULTS=0` switches all of it off, `KZ_HZB=0` only that one, as environment variables
before you start `K2XPC.exe`. A development build (`kz2.exe`) has none of them on unless you set them.

"The result" was measured on 2026-12-26 with an earlier and much smaller set.

<!-- cards: switches -->
```
KZ_ANIM_NATIVE=1
KZ_REVERB_NATIVE=1
KZ_SYNTH_NATIVE=1
KZ_UPDATE_NATIVE=1
KZ_GEOMETRY_NATIVE=1
KZ_FEEDER_NATIVE=1
KZ_VERTICES_NATIVE=1
KZ_PROBES_NATIVE=2
KZ_FORWARD_NATIVE=1
KZ_SHADOWS_NATIVE=1
KZ_RAYCAST_NATIVE=1
KZ_KDTREE_NATIVE=1
KZ_COLLIDE_WHOLE=1
KZ_INTEGRATE_NATIVE=1
KZ_VISIBILITY_NATIVE=1
KZ_SKIN=1
KZ_SKIN_CARD=1
KZ_SKIN_GROUPS=16
KZ_MIX_NATIVE=1
KZ_MP3_NATIVE=1
KZ_DECALS_NATIVE=1
KZ_LIGHTS_NATIVE=1
KZ_SCHEDULE_NATIVE=1
KZ_VISIBLE=1
KZ_PARTICLE_VERTEX=1
KZ_LIGHT_PROBES=1
KZ_RAYS_NATIVE=1
KZ_PHYSICS_RAYS=1
KZ_COLLIDE=1
KZ_TRIANGLES=1
KZ_ASIDE=1
KZ_TASK_SLOTS=1
KZ_LIGHTS_EARLY=1
KZ_RAY_SPLIT=32
KZ_SOUND_RAYS=33
KZ_LIST_HALVES=4
KZ_SHADOW_PARTS=3
KZ_TICK_SPREAD=16
KZ_MIND_START=28
KZ_DECALS_FIRST=1
KZ_PARTICLE_FEEDERS=1
KZ_PARTICLE_GROUPS=3
KZ_MANAGER_NATIVE=1
KZ_PHYSICS_LOCK=1
KZ_HZB=1
KZ_QUEUE_STAGES=1
KZ_INDEX_KEEP=1
KZ_VERTEX_KEEP=2
KZ_MEMORY_AHEAD=1
KZ_PASS_ONCE=1
KZ_PIECE=100000
KZ_DEPTH_STRAIGHT=1
KZ_GRADING_FOUR=1
KZ_SCENE_NEW=1
KZ_HALVES_FOUR=1
KZ_PROBE_HOMES=1
KZ_DRAW_SAME=1
KZ_MOUSE_READER=2 on Windows
KZ_CARD_WATCH=1 on Windows
KZ_MOUSE_CUT=1
KZ_PRESENT_THREAD=1
KZ_POST_AT_ONCE=1
KZ_MENU_FPS=60
KZ_PRESENT_RESERVE=auto
KZ_QUEUE_DRAIN=1
KZ_EARLY_BLOCKS=2
KZ_READER=3
KZ_BEAT=2 on Windows, 3 on Linux
KZ_MIND_PIECES=8 on Windows, 2 on Linux
KZ_VERTEX_VRAM=1 on Windows
KZ_FRAMES_AHEAD=auto on Windows
KZ_LEAD=auto on Linux
KZ_ARRIVE=auto on Linux
KZ_LEAVE_OUT=2 on Linux
KZ_AHEAD_TIGHT=70 on Linux
KZ_DRAW_RECORDS=3 on Linux
```
<!-- end -->

How many frames the game works ahead is a choice in the menu (FRAMES AHEAD: AUTO, 0, 1, 2): more helps where a frame has much to do, and each costs up to one frame of delay. Without any of the switches the game runs as upstream made it, but for the
changes marked "always on".

## Taking pieces of it

- **Some only work together.** Each page names what it depends on, under "Interactions". The clearest case:
  [decals-first](../changes/runtime/decals-first.md) and [particles-before](../changes/runtime/particles-before.md)
  gained nothing alone (the second is off by now).
- **Ten parts of it, as of 2026-12-28, are pull requests upstream**, [146](https://github.com/dodoflump/K2XPC/pull/146) to [155](https://github.com/dodoflump/K2XPC/pull/155); 146 to 149 are in upstream since 1.1.3.
- **An older cleaned-up series exists** (2026-12-26). The branch
  [`cpu-series-16`](https://github.com/BevelTipDrip/K2XPC-BTD-Collaboration/tree/cpu-series-16) has sixteen steps of the work as
  separate commits on 1.1.0, each with its measurement: from the waits and the split jobs to the kept vertices and index lists and the test for
  hidden objects. Every commit passes the project's four test suites, and the whole compiles on Linux and passes the SPURS tests there. It has less
  than the build this page describes: for example no sound rays at the console's rate, and none of the whole programs in C++.
  (`cpu-series` and `cpu-series-15` are older forms.) Those two have a fault in their sixth step that
  can end the game when there are many particle systems; `cpu-series-16` has the correction.
- **It has been built and run on Windows with an NVIDIA card, and on a Steam Deck.** Cards of AMD and Intel on Windows: not tried.
- Nothing of the game is in this repository: no code, no data, no pictures. The addresses in the pages are of the
  game's update 1.29.
- This work was done by the owner of the fork together with Claude Code, Anthropic's coding agent, which wrote most of
  the code and these pages. The commits say so.
