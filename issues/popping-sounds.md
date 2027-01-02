---
id: popping-sounds
kind: issue
title: "Small popping sounds all the time, like bullet impacts but not right"
state: done
priority: high
opened: 2027-01-02
updated: 2027-01-02
cards:
  - "[[mix-native]]"
  - "[[mp3-native]]"
  - "[[reverb-native]]"
  - "[[synth-native]]"
  - "[[sound-rays]]"
docs:
  - data/popping-sounds-2027-01-02.txt
---
## Now (2027-01-02): verified, goes out with 0.3.0

The user, asked whether the popping sounds are gone on the Deck: "Confirmed, it is fixed."

## Before (2027-01-02, 03:50): mended, in the user's versions

In our line since a008f08 (on the fork), on the PC (`play-names`) and on the Deck since 03:45. No pop left in the recordings; on and off by turns all 15 pops lie in the turns without. It costs the Deck 0.33 ms of worker time a frame.
Left then: the user's word; a release, as 0.1.0 to 0.2.0 have the fault (their decision); **the other kinds of sound were compared with the original the same night: no difference found** (weapons, explosions, impacts in three places), but in the dense ones a short fault would not show. How it was missed: [review](../docs/review.md).

The user: "It sounds to me like there's random small sounds, almost like a bullet impact but more "poppy" or slightly corrupted? It's there's constantly, and it doesn't sound muffled or anything like that." And from the recordings: "some of the
bullet impacts aren't getting routed through the audio propagation/filtering layer, so they're getting played at full volume alongside the background game music."
**That is it.** [[sound-rays]] asks what stands between the ear and each sound every 33 ms and no longer in every frame. A sound that begins in between is heard at full loudness until the next time. 25 pops in 37 s standing still; none with the
rays in every frame, none at 30 fps with the engine's own way, none with the correction (a sound that begins is asked for in the same frame). [Data](../docs/data/popping-sounds-2027-01-02.txt).

## Ruled out

- The sound programs written anew (mix, MP3, reverb, synth): the pops stay with the original ones.
- The frame rate by itself: 33.7 sounds begin a second at 237 fps, 30.5 at 30.

## Timeline

- 2027-01-02: opened; recordings made and sent to the user; they heard the pops with our version and not with the original; cause found, correction tried.
