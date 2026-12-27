# What Guerrilla published about Killzone 2's visibility and shadows

Researched 2026-12-27 by a sub-agent, from public talks only. [N], [S] and [K3] were read as PDFs; [D], [P], [V] and [A] only as a fetch tool's transcription, so check the wording there before quoting it. The quotes were not checked a second time.
Nothing here is measured by us unless it says so.

| | Source |
|---|---|
| [N] | Valient, GDC 2009, extended notes: https://www.guerrilla-games.com/media/News/Files/GDC09_Valient_Rendering_Technology_Of_Killzone_2_Extended_Presenter_Notes.pdf |
| [S] | the same talk, slides: https://www.guerrilla-games.com/media/News/Files/GDC09_Valient_Rendering_Technology_Of_Killzone_2.pdf |
| [K3] | Valient, SIGGRAPH 2011, Killzone 3: https://www.guerrilla-games.com/media/News/Files/Siggraph2011_MichalValient_OcclusionInKillzone3.pdf |
| [D] | Develop 2007: https://www.slideshare.net/slideshow/deferred-rendering-in-killzone-2-9691589/9691589 |
| [P] | the SPU case study, 2009: https://www.slideshare.net/slideshow/the-playstation3s-spus-in-the-real-world-a-killzone-2-case-study-9886224/9886224 |
| [V] | Vale, GDC 2011: https://www.slideshare.net/guerrillagames/practical-occlusion-culling-on-ps3 |
| [A] | SIGGRAPH 2011, abstract: https://history.siggraph.org/learning/practical-occlusion-culling-in-killzone-3-will-vale-second-intention-limited-contract-rd-for-guerrilla-bv-by-valient/ |

## Visibility

- Killzone 2 has occlusion culling: "a geometric occlusion system with zones linked by portals and manually-placed blocker geometry" [A]. That is what we found in elf13: planes, openings between zones, and volumes that hide what lies wholly inside them
  ([visible-native](../changes/spurs/visible-native.md)). The two places we measured have no such volumes in view.
- An older system is described as static, serial, 10 to 30 % of one SPU, and "can't feed RSX until it's done"; blockers can also hide portals [V6, V7]. That this is Killzone 2's is inferred.
- Killzone 3 replaced it by depth drawn on the SPUs: portals were hard to edit, unpredictable in cost, and did not suit large outdoor levels [A, K3 p. 9]. [hzb](../changes/renderer/hzb.md) is our answer to the same.
- Order in a frame [P56]: the camera's query, then the jobs for transparent things, lights and geometry; the lights' job starts further queries for casters of shadows, then their lists. About 6 queries and 2,000 objects drawn [P9].

## Shadows

- **Each caster is tested twice: does it appear in the shadow map, and does it cast a shadow into the camera's view** [N7]. We had assumed the second test was missing. It is against the camera's view, not against what is really to be seen.
- **Small casters are left out.** Limits per object, each light can shift them, unimportant objects "will stop the shadow casting quite early" [N7]. No fade is mentioned. [N7]: small on the screen or in the map; [S19]: small in both.
- Sun: up to four parts, the last without shadows in the example [S26 to S29]; that fits the three maps we see. The final shadow is the darker one of the live and the baked one, "so we can drop real-time shadows without visual glitch" [N6]: true for what
  does not move, as only that is baked. Characters write "not in shadow" there [S25].
- Maps are kept steady: bounding sphere, no rotation, whole texels [S36, N7, N8].
- Other lights: below a size on the screen a light's shadow fades, then its map is not made at all [N4, N5]. One map is used again for all lights [D32]. A light's pixels are counted by the card, and the card itself leaves out both the map and the light when
  there are none; the processor never reads the count [N4].

## Not found

Cached shadow maps, updates spread over frames, anything that uses the last frame's result, distances of the levels of detail, dependence on frame time, milliseconds for culling, how textures stream.

## Shadows that pop in: what could be behind it [all inferred]

| The game's own: the same distance each time, in every build | A fault of the port: brief, or another place each time |
|---|---|
| a caster crosses its size limit, without a fade | a count or picture of an older frame |
| something that moves enters the sun's last part, which has no live shadow | order or omission of work on the one map all lights share |
| an opening or a volume hides the caster | lists or vertices read after their memory was used again |

FIELD OF VIEW goes into the scale by which distances are judged (`detail_view` in the code), so a wider one than the console's may move such limits closer. LEVEL OF DETAIL changes the same scale for elf13, which also runs for the shadow maps; whether the
casters' size limits go by it is not known.
