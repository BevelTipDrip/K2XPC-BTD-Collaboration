---
id: popping-sounds
kind: issue
title: "Small popping sounds all the time, like bullet impacts but not right"
state: in progress
priority: high
opened: 2027-01-02
updated: 2027-01-02
cards:
  - "[[mix-native]]"
  - "[[mp3-native]]"
  - "[[reverb-native]]"
  - "[[synth-native]]"
  - "[[sound-rays]]"
docs: []
---
## Now (2027-01-02)

The user: "It sounds to me like there's random small sounds, almost like a bullet impact but more "poppy" or slightly corrupted? It's there's constantly, and it doesn't sound muffled or anything like that." (heard on the Steam Deck, 10 to 15 minutes of play).
**Found:** standing still in the second level the game starts some 30 sounds a second, and about 20 of them are bullet impacts (asked for at 45F944, in sub_0045F668, next to the class ImpactEffectInstance [inferred from the neighbouring tables]).
Whether these are what the user hears is not known yet: four recordings of 17 s are with them (everything; without the impacts; only impacts and background; the same with the original sound code).

## Ruled out

- **The frame rate:** 33.7 sounds a second at 237 fps, 30.5 at 30.
- **The sound programs written anew,** in this spot and by numbers only: short peaks above 2 kHz 27 a minute with them, 31 without (mix, MP3, reverb, synth; one run each). No jumps between two samples, no gaps.

## Evidence

PC, second level (heavy-level2, smoky), muted, `KZ_AUDIO_DUMP`; `tools/spu/pops.py`. The spot is loud: of made-up pops of 3 ms a third to most are found, by their height, so small ones can hide in it.
`test/sound-begins` (only on this PC): `KZ_SOUND_BEGINS=file` writes down every sound that begins; `KZ_SOUND_ONLY` and `KZ_SOUND_NOT=45F944` play only the impacts, or all but them.
With the sound rays as the engine has them (`KZ_SOUND_RAYS=0`, `KZ_KDTREE_NATIVE=0`) 66 short peaks a minute for 27: one run, not looked into.

## Open

- The recordings are of the PC. The Deck's log was not read: it slept. Gaps in its sound ("ran dry") would be there.
- Impacts begin without knowing what stands between them and the ear (the rays answer later): whether they are heard unmuffled until then, and whether that is so on the console.

## Timeline

- 2027-01-02: opened; recordings made and sent to the user.
