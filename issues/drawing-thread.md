---
id: drawing-thread
kind: issue
title: "The drawing thread sets the pace in heavy places: 3,500 draws, one by one"
state: in progress
priority: high
opened: 2026-12-24
updated: 2027-01-02
cards:
  - "[[small-textures]]"
  - "[[textures-stay]]"
  - "[[f9-recorder]]"
  - "[[queue-stages]]"
  - "[[ring-vram]]"
  - "[[vertex-keep]]"
  - "[[draw-unchanged]]"
  - "[[skin-card]]"
  - "[[reader-rests]]"
  - "[[probe-homes]]"
  - "[[draw-records]]"
issues:
  - "[[main-thread-waits]]"
  - "[[upstream-contributions]]"
docs:
  - data/drawing-thread-2026-12-24.txt
  - data/small-textures-2026-12-24.txt
  - data/f9-recorder-2026-12-24.txt
  - data/series-second-half-2026-12-24.txt
  - data/bridge-main-thread-2027-01-01.txt
---
## Now (2027-01-02): on the Deck textures and the recorder are left

- On this PC it is not the limit any more: 0.2.0 holds the cap of 237 at the bridge ([release 0.2.0](../docs/data/release-0.2.0-2027-01-01.txt), part 2).
- **On the Steam Deck all of it counts**, as processor and card share the power ([[deck-battle]]). Our four drawing threads at the bridge: 21.4 ms a frame in 0.1.1, 18.0 on 2027-01-01, some 15 with [[reader-rests]]
  ([data](../docs/data/bridge-main-thread-2027-01-01.txt), 10 and 11): this thread 7.3, the reader 2.2 (5.1 before), the recorder 4.3, the presenter 1.1.
- **Not explained:** a draw costs 2.5 us on this thread, as in 0.1.1. Targets and state are cheaper since, textures (1.56 to 1.90 ms a frame) and vertices (0.76 to 1.01) dearer. [[probe-homes]] has less than half of the textures' part, and it
  pays: without it this thread needs 7.89 ms, with it 7.32 (data, 12).
- **The recorder is three quarters the driver.** In the depth-only draws most changes of pipeline come from the vertices' format alone ([data](../docs/data/cheaper-work-2026-12-31.txt), 4a): not followed up.
- **Next:** where the textures' time goes, by line, on the version of today.

## Before (2027-01-01, night): on the Deck textures are the dearest part, and the reader was never looked at

At the bridge the four threads take 18 ms of processor time a frame (21.4 in 0.1.1), and the Deck is at its limit of power there, so all of it counts ([data](../docs/data/bridge-main-thread-2027-01-01.txt), 10).
- **A draw costs 2.5 us on this thread, as before the work of the 31st:** targets and state are a third and a quarter cheaper, textures (1.56 to 1.90 ms a frame) and vertices (0.76 to 1.01) dearer. **Not proven:** [[probe-homes]] has part of it. It uploads a probe once for each material that uses it (known when it was made), and was never tried on the Deck. **Measured the same night: it pays on the Deck too**, 7.89 to 7.32 ms of this thread; the uploads cost it 0.09 ms, the sets it saves were 0.49. So less than half of what textures cost more comes from it; the rest is not known.
- **The reader (5.0 ms) was made on 24 December ([[queue-stages]]) and nothing was done to it since.** **[[reader-rests]], the same night: 5.09 to 2.18 ms**, all threads 49.0 to 45.3. A fifth of it was looking without a pause, a third comparing registers one by one; what had been suspected before sampling was not it.
- The recorder (4.4 ms) is the driver for three quarters.

## Before (2026-12-31, 20:40): the buffer and the merged draws are built, for the Deck

[[draw-records]]: a draw's constants by a number in one buffer, and draws in a row that differ in nothing else as one call: 100,000 draws in 54,000 calls, the same picture. On the PC nothing gained (0.28 to 0.27 us a draw), as worked out before. To be measured on the Steam Deck, whose driver takes 1.9 us a draw.

## Before (2026-12-31, 16:00): at the bridge it is not the limit any more

With [[draw-unchanged]] and [[skin-card]] it needs 3.1 to 3.3 ms a frame there, not 4.0; on the screen 1 % / 0.1 % low 193 / 176 and 192 / 172 to 237 / 207 and 237 / 226 ([data](../docs/data/skin-card-2026-12-31.txt), 6). In the PC's test version (setup/skin-and-sound-2026-12-31 b51151a), waiting for the user's own try.
Later, agreed with the user: one buffer for the data of all draws ("we can attack the buffer later"), then the shadow maps' draws merged.

## Before (2026-12-31, afternoon): 2 is built and holds

**[[draw-unchanged]]** (the user: "Yes, let's do that, everything on the list is a good candidate."): at the bridge 1.11 to 0.98 us a draw, on the screen 181.9 / 160.7 and 202.5 / 179.4 to 212.0 / 188.3 and 236.7 / 198.2 (1 % / 0.1 % low, two runs of 48 s each). In the test version, waiting for the user's own try. Next on the list was one record for each draw in one big buffer; measured before building it: it saves the recorder at most 0.3 to 0.5 ms a frame, which is not the limit on the PC, and this thread nothing. Skinning on the card promises more, here and on the Deck ([[spu-work-on-the-gpu]]); the shadow maps on a thread of their own only if still needed. A core of its own: the user is thinking about it; MediEvil's try was rejected.

## Before (2026-12-31, noon): many draws, each done in full

The user: "What makes the draw thread so expensive? Is there a way we can make it significantly cheaper? Or a better way to handle these things?" [Data](../docs/data/bridge-2026-12-31.txt), last part. No single part stands out: some 3,500 draws at 1.1 to 1.2 us, one after the other on one thread. **The vertex copies are not half of it** (corrects the next section): some 0.9 of 4.2 ms.
**Proposed, not begun; gains are estimates from the fit, not measured:**
1. **Declined by the user 2026-12-31** ("I'd rather not do 1, but 2 sounds interesting, as does 3"): the two far sun shadow maps in turns, each every second frame (718 and 579 of 3,472 draws): some 650 draws and 140 vertex copies fewer a frame, about 0.6 ms. The picture must then be read with the camera the map was drawn with. Not at low frame rates.
2. A short way for draws that differ from the one before only in mesh and constants (57 %): targets, programs, textures and state are looked up again for each now. Better each part by itself: the target stays in 96 % of the draws, the state in 80. At most 1.2 ms, half of that more likely.
3. The shadow maps prepared by a thread of their own beside the rest of the frame. The largest and riskiest. As one block (1,404 of the first 1,469 draws, one fragment program, one state), not draw by draw: that gained nothing in MediEvil.

2 before 3: 1,399 of the 1,982 draws that 2 shortens are the shadow maps', so 3 is worth less after it; measure in between. To start the thread earlier brings nothing at the bridge: it has nothing to do for 0.06 of 4.36 ms.

**MediEvil read again for this** ([study](../docs/study-medievil-performance.md), last section): what 2 is, it has in parts, each measured: a memory for the render state (+9 %), constants copied by the reading stage (+11 %) and used again (1 % / 0.1 % low 179 / 145 to 188 / 153), one for sets of textures (+5.6 %). Of these only the last is here, in part. So 2 in this order: (a) note which group of registers changed, where they are written (`backend_set`, the only way in with the stages on); (b) targets, (c) fixed state and pipeline key, (d) texture set, (e) constants again when nothing in them changed.

**How others do it (web, 2026-12-31;** the user: "It might be worth looking into ways that modern engines optimize these things too"). Read at the source: RPCS3's pull requests and Cemu's code; the rest from a search.
- **Cemu** keeps a "draw pass" open: vertex and constant changes only set marks, a change of anything else ends it ([LatteCommandProcessor.cpp](https://github.com/cemu-project/Cemu/blob/main/src/Cafe/HW/Latte/Core/LatteCommandProcessor.cpp)). That is 2. DXVK and RPCS3 mark groups of state in the same way.
- **RPCS3** (the same graphics chip), its author's numbers, whole program: nothing changed between draws, so the descriptors stay, with two sets instead of one: 10 to 15 % ([17327](https://github.com/RPCS3/rpcs3/pull/17327)); one record for each draw in one big buffer, only its number handed over: 10 to 20 %, most on Mesa ([17427](https://github.com/RPCS3/rpcs3/pull/17427)). A draw for each instance of the same mesh helps single games only.
- **Merging** draws with equal state into one multi-draw (VK_EXT_multi_draw) helps the recorder and the driver, not this thread. The shadow maps would suit it. Needs the record for each draw first.
- **Native engines** (Unreal, Unity) keep finished draws until something changes, sort by state and record on several threads. Unity's batcher does not lower the number of draws, only what is set up between them: 1.2 to 4 times less CPU time by its maker.
- Does not fit: sorting draws (the game's order counts), culling on the card (the commands must be read all the same), old command buffers again (the data is new each frame).

## Before (2026-12-31, morning): the vertex uploads are half of it

A session of the user in the battle at LEVEL OF DETAIL 300: the thread is busy all of 4.6 ms a frame. Cost by a fit over all frames (r 0.98): 0.46 ms per 1,000 draws, **2.1 ms per 1,000 vertex uploads**, 0.16 per 100 small textures ([data](../docs/data/long-ticks-2026-12-31.txt), 7; tools/k2xdrawcost.py). 1,070 uploads, 3,800 draws. To find out with an F9 of the place: whose they are, how many are the same object again in another pass, and whether they can be seen. Ideas, not built: copy each changed range once a frame for all passes; copies on a helper thread; the SPU writes straight into video memory.

**F9 there (05:22), data 9 to 12:** while the view moves, all light probes change: 100 to 570 small textures a frame, up to 0.9 ms (the user: "very slightly moving the mouse agitated it"). 545 of 1,339 solid draws are hidden although [[hzb]] is on (the user's guess: "something that breaking culling"). Shadow maps are 1,443 of 3,470 draws. The vertex copies are spread over all kinds; only 100 of 1,046 are the same range again.

**At the bridge, by the lows ([data](../docs/data/bridge-2026-12-31.txt)):** start version 164.6 / 148.1, with [[probe-homes]] and [[card-watch]] 180.0 / 169.6. [[copies-later]] and boxes in pieces bring nothing. **The thread shares its core:** alone on one (tools/k2xpin.py, from outside) it needs 3.3 instead of 3.8 ms a frame, and the 1 % low is at the cap (237.0 against 216.7 in 48 s of the same view). Proposed to the user: built into the test version, only with eight cores or more ([[main-core]]: for the main thread it did not pay).

**Since 12:06 the first two are in the version the user starts** (release/btd-0.1 d62aea1): 187.7 / 174.5 there. **Before that, in the test version (feature/card-watch 2f43fa4, package play-names, `k2xplay.py --test`):** [[probe-homes]] (0.5 ms with every probe new), [[card-watch]], and boxes in pieces ([[hzb]], off: hides little on the beach). Next: the user records the way to the balcony (`--test --god --route balcony`), then all of it is measured there. The beach has not become dearer: [data](../docs/data/beach-versions-2026-12-31.txt).

**Proposed before that:** (1) the probes no longer on the drawing thread: our own wws05 ([[light-probes]]) puts them where the card reads them; (2) why hzb lets 545 hidden draws through; then (3) shadow casters whose shadow cannot be seen.

## Before (2026-12-26, night): the index lists were it

**[[index-keep]]** with **[[vertex-keep]]**: 1 % low while the camera moves 179 to 205 fps, shooting 174 to 195 (before the limiter). The plan had been helpers that prepare draws ahead; counting what changes from one draw to the next showed that 99.7 % of the
indices were converted and sent anew for nothing. What is left of draw(): 1.0 us each. Not worth helpers now. On six cores the workers set the pace: shooting gains 5 %, moving loses 5 %.

## Before (2026-12-26): this is the limit while the camera moves

[Data](../docs/data/drawing-thread-2026-12-26.txt), C. All of the longest 1 % of the frames have some 2,750 draws; the thread is idle for 0.01 to 0.13 of their 5.6 ms, 3.8 of them inside draw() (1.4 us a draw). Views with 800 draws: idle for 2.6 of 4.2 ms.
**Proposed, not begun:** see below for what was thought of before; what each part of draw() costs has to be measured anew, without job recording.

## Before (2026-12-24, evening)

**Built and measured since:** [[small-textures]], [[textures-stay]] and [[f9-recorder]], all in the series for upstream (steps 10 to 12). [Data](../docs/data/series-second-half-2026-12-24.txt).

| 1.1.0, before the limiter | plain | nine steps | + these three |
|---|---|---|---|
| second level, still: average, 1 % / 0.1 % low | 119, 89 / 80 fps | 134, 114 / 109 | **156, 131 / 124** |
| the same, swinging view | 165, 87 / 81 | 179, 102 / 95 | **192, 117 / 108** |
| Corinth Sands, smoke | 135, 100 / 93 | 166, 135 / 129 | **192, 156 / 146** |
| Corinth Sands, the way round | 182, 125 / 114 | 231, 196 / 185 | **237, 216 / 201** |

- **[[queue-stages]] is not the way to even frames:** average +11 %, 1 % low +5 to 9 fps in the heavy views, but frame to frame p99 1.87 to 2.24 ms there, the light view worse (1 % low 218 to 200), six cores worse (140 to 125). Off by default.
- [[decals-first]], [[particles-before]] and [[tick-spread]] pay little without it: 1 % low 156 to 161 at Corinth Sands, nothing at the second level.
- **What is uneven is random:** with the two threads 23 to 25 % of the frames differ from their neighbour by over 1 ms, 7 % without; no pattern, 1 to 2 % of it has the period of the tick.

**Next, proposed to the user, not built: an even pace.** The game is two frames ahead, so a frame that is ready early can wait. Shown at the running mean plus 0.15 ms, a simulation of the recorded frames gives 174 to 170 fps on the
average, 1 % / 0.1 % low 135 / 126 to 162 / 159, frame to frame p99 2.35 to 0.06 ms; with the view swinging 2.5 to 1.6 ms, as the scene itself changes. With it the two threads might pay after all. Then helpers that prepare draws ahead.

**Open:** one run, 15:55, of some 60 this afternoon did not end when asked to (sx-1; see the data of [[small-textures]]). k2xauto.py keeps the stacks if it comes back.

## Before that (2026-12-24, afternoon)


**The user, after playing the series on 1.1.0:** "Nothing looks wrong to me. My play test was pretty good, though the frametime instability still gives a bit of a "juddery" feel. Overall the improvement is massive from the upstream repo. There's still a lot of
performance on the table." And: "I agree looking into splitting this part of the render pipeline similar to how MediEvil is set up is a good next step." So: evenness from frame to frame first, then the lows, then the average.

**Where it stands** (start of the second level, the user's settings, LEVEL OF DETAIL 200 %, the series; [data](../docs/data/drawing-thread-2026-12-24.txt)): 6.65 ms a frame, the card busy 3.5. One thread reads the commands and prepares every draw. Upstream's own
clock of what it does in `draw()`, us a frame, 2,490 draws:

| textures | state and pass | programs | vertices | indices | targets | all |
|---|---|---|---|---|---|---|
| 1,140 | 1,030 | 640 | 580 | 510 | 360 | 4,260 |

The rest, some 2 ms, is reading the commands ([[queue-stages]] takes that to another thread) and what lies between.

- **560 light probes a frame**, 8x8 texels, 256 bytes each (wws05 writes them to new memory every frame; at 100 % detail 455; none in the light view). Each is looked up, hashed, gets an image, a copy command with barriers and a view of its own.
  Beyond what the same draws cost without them: 610 to 780 us a frame, 1.35 to 1.43 us each, in three runs [worked out from the light view's cost a draw, not measured directly]. What they cost the recorder and the card is not measured.
- **Page protection is not it:** 419 write faults in a whole run (upstream compares small textures since 1.1.0 and does not watch them).
- **Locks:** on this thread all waiting in the kernel together (card, locks, wake-ups) is 3.5 % of the samples with plain 1.1.0 and with the series, 4.2 % in `work`: 0.25 ms a frame at most. Short spins on a lock would count as work here. The other
  threads: not measured.

**Rings, asked by the user:** there are two. `ring`: constants, indices, staging, in system memory (in VRAM it gained nothing, [[ring-vram]]); `vmem`: changing vertices, in VRAM, filled by one copy a batch. Finished draws go to a recorder thread as a list for each batch.

**MediEvil** (its kb, read 2026-12-24): its large gains came with the port it descends from (God of War III, Bloodborne; measured there): the stages with the recorder +19 to 32 %, helpers that prepare draws ahead +28 %, the ring for constants +11 %, labels written
by the recorder +9 %, remembering render state +9 %, sets of textures +5.6 %. Its own: fewer locks in look-ups +17 %, reuse of constants within a command buffer (81 % of the bytes). What failed: a helper for the textures of each draw (waiting for it cost
more than it saved), one wake a copy, moving small copies to other threads. "Its stage B stayed the limit" at 1.5 to 1.7 us a draw; ours is at 1.7.
"Batching small writes until the end of the frame" was not found there by that name: batches a chunk, 512 KB or a draw.

**"Twin writes"** (the user, 2026-12-24: "The batching is called something like "twin writes" or something along those lines."): MediEvil's GPU write twins. When the game writes to a page that holds unfinished results of the card, the port keeps a copy of the bytes and
goes on; it neither downloads nor waits, and compares later. Each such write had waited some 2.8 ms there. Here that case does not occur at the heavy place: in the recorded frames the CPU never waits for the card (no page, report or download waits).
**The other direction does:** the card stands idle 1.77 ms a frame, in 19 gaps, one before each batch, and spends 0.65 ms on copies before the draws. The user's rule: "any action where the CPU waits on GPU data, or the GPU waits on CPU data even if small, Can
potentially drain the render pipeline, or at least reduce the amount of saturation." So the drawing thread is what to shorten.

**In this order** (1 and 2 approved by the user 2026-12-24: "Yes, you can build those and push."):
1. The light probes together: written into one texture (or buffer) a batch, with one copy and one barrier, drawn from there. Up to 0.7 ms of 6.65. Needs a change in how the fragment programs find that texture.
2. [[queue-stages]] and the two others of the second round into the series for upstream: they pay here (184 to 210 fps at 100 % detail).
3. Helpers that prepare draws ahead, a batch at a time and checked, not a hand-over for each draw.
4. Measure the locks: waits over 1 us on the drawing thread, the recorder and the main thread, by lock.

## Evidence

[Data](../docs/data/drawing-thread-2026-12-24.txt), [heavy place](../docs/data/heavy-level2-2026-12-24.txt).

## Timeline

- 2026-12-24: opened after the user's play test; the question about rings, locks and small writes came from the user.
- 2026-12-24, evening: small textures, textures that stay, the F9 recorder; the second round carried over to 1.1.0 and measured: the two threads give frames, not evenness. The user on assets: "We should probably hold onto assets in VRAM
  longer in general".
- 2027-01-01: the four threads on the Deck by function and line; the reader rests; the probes' homes measured there.
