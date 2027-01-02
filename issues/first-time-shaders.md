---
id: first-time-shaders
kind: issue
title: "Big single spikes when something is seen for the first time: shaders that the launcher does not prepare"
state: in progress
priority: high
opened: 2027-01-02
updated: 2027-01-02
cards:
  - "[[more-shaders]]"
issues: []
docs:
  - data/stress-route-2027-01-02.txt
---
## Now (2027-01-02)

The user, in the new area: "there was a few isolated high amplitute spikes, which I imagine are a seperate problem." **They are.** Seven times a shader was made for the first time while they played, 243 ms in all, the longest frame 168 ms; each of the big spikes lies there.
In the replay the same ones took 1.4 ms, as the driver had kept them. [Data](../docs/data/stress-route-2027-01-02.txt), 2.

The launcher prepares 9,105 from a list, `runtime/game/shaders/pipelines.k2x`. That list is upstream's, from what they had played by 1.0.5; what it lacks is made when it is first drawn, and the frame waits. So every player has these hitches once in each new place.

**Built with the user's go the same day: [[more-shaders]]**, branch `feature/more-shaders` (local): 64 more; on the stress route 3 are made while playing in place of 16. Left: the Deck, the user's own play, and to add what every further session collects.

**The idea was:** add what our own play has collected (`userdata/gpu/pipelines.bin` of the PC and of the Deck) with `tools/shaders/pipeline_list.py ... --add`. The list names programs by checksum only, nothing of the game is in it.

**To watch:** the list lies in the package's `sdk/`, which counts for the stamp of the game code: changed there, everybody builds the game again ([[player-build]]). Either our additions go elsewhere (into the exe), or with the next release that needs a new build anyway.

## Ruled out

- The card, the processor's work, the logic tick: in those frames the card has nearly nothing to do, and the recording thread stands in one batch.

## Evidence

[stress-route-2027-01-02.txt](../docs/data/stress-route-2027-01-02.txt)

## Timeline

- 2027-01-02: opened.
