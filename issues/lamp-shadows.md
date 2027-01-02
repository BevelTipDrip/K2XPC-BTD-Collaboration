---
id: lamp-shadows
kind: issue
title: "Lamps' shadow maps: 30 a frame in the stress area, half of all draws, and 85 % of them paint the same as in the frame before"
state: open
priority: high
opened: 2027-01-02
updated: 2027-01-02
cards: []
issues:
  - "[[drawing-thread]]"
  - "[[deck-battle]]"
  - "[[hidden-objects]]"
docs:
  - data/stress-route-2027-01-02.txt
---
## Now (2027-01-02)

Found while profiling the user's stress route (an area with many lamps). **Each lamp that throws shadows has a map of its own, and the game draws all 30 anew in every frame: about 2,500 of 4,000 to 5,000 draws.** In four frames in a row 83 to 87 % of these draws were
word for word the same as in the frame before: lamps and walls stand still, only bodies move. [Data](../docs/data/stress-route-2027-01-02.txt), 5.

**What it would bring at most, PC** (the user: "Yes, you can start on both"; branch `feature/lamp-maps`, by turns, data part 6): leaving 2,581 repeats a frame out saves 0.57 ms of the drawing thread, but 0.2 ms of the frame, as the card sets the pace there: 1 % / 0.1 % low 204 / 183 to 220 / 213 without
a limit. **The Deck: 143 missed refreshes as it was, 59 without the repeats**, in the same time and by turns (data, 6); the drawing thread 1.0 ms less a frame, the card 0.4. So it is worth building there.

**Idea:** keep for each lamp a picture of what stands still, and in each frame copy it and draw only what moves. Nothing changes in the picture: the same draws, only not painted twice.

1. Done 2027-01-02, see above. First what it can bring at most: a test that leaves these draws out after the first time (shadows wrong, times right), on the Deck and the PC.
2. Then in the renderer: recognise the lamp (its matrix), compare each draw with the one of the frame before (state, constants, whether its vertices were written since), keep the map of the ones that stay.
3. Later perhaps in front of it: the engine's own jobs (elf13, elf06) need not list what is kept.

**To watch:** the place of vertices that the engine writes anew (bodies) changes each frame; draws that use the picture's alpha; lamps that flicker change no map, those that move change all of it; doors and wreckage that begin to move; memory for 30 maps and more.

Only in places with lamps: on the beach there is one such map with 24 draws, and the sun's maps move with the view.

## Ruled out

## Evidence

[stress-route-2027-01-02.txt](../docs/data/stress-route-2027-01-02.txt)

## Timeline

- 2027-01-02: opened, after the user recorded the route ("This area appears to stress out even my PC").
