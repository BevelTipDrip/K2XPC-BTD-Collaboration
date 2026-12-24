---
id: upstream-contributions
kind: issue
title: "How changes go to upstream K2XPC: licence, rules, form, whose words"
state: open
opened: 2026-12-22
updated: 2026-12-22
cards: []
docs: []
---
## Now (2026-12-22)

**The aim of all our work (the user, 2026-12-23):** "I don't plan to maintain my own version of this, I really just want to submit PRs upstream that improve
performance. The only way I'd take over developement is if it was abandoned." So `main` stays upstream's, and what counts is a clean branch from
`upstream/main` for each improvement, small, with its measurements.

Candidates, best first (each needs the user's go; a pull request too):
1. The stamp of the game code (`fix/game-stamp-pycache`): done, on its own already; to be tried on 1.0.9.
2. `KZ_ASIDE=1` as the default: one line, the largest gain so far (0.1 % low 77 to 97 fps); needs repeats, and a look at processors with fewer cores.
3. The log kept in memory while frames run (card log-memory).
4. Long ray jobs shared (card ray-split), after its check is completed.
5. Particle rays from memory (card ray-memory; needs 4): the largest gain in the lows of a light view; after a play test.
6. Two frames ahead of the card (card frames-ahead): small, stands by itself, the largest gain in evenness; a setting, as it costs a frame of delay.
7. Two programs for the particle update (card particle-feeders): stands by itself; after a play test and other levels.
8. Lights and shadows beside the geometry (card lights-early): after a play test, and other levels.
9. The geometry pass by two tasks (card list-halves): smoky view 5.29 to 4.80 ms, 1 % low 149 to 164 fps; needs a call in the translated SPU code, so players build their game code again. After a play test and other levels.
10. Skinning by native code (card skin-native): stands by itself, same result within rounding; helps the lows once the draw lists are shorter.
11. Decals first (card decals-first) with the particles of the update before (card particles-before): the second needs the first; two hooks and a copy of what the update changes. After a play test and other levels.
12. Two stages of the command queue (card queue-stages): stands by itself, pays where draws are the limit.
13. The parts of a logic tick apart (card tick-spread): one small file and two hooks, no other change needed; pays where the main thread has time in hand.
14. Coroutines that end without unwinding (card plain-jump): one line in fiber.cpp; correct and small, no visible gain.


**Licence** (the user, 2026-12-22): "I imagine we just need to use the same license as upstream, when we get to the point
of submitting PRs, we can figure that out." So our changes take upstream's licence; what that licence is waits for
the first pull request (upstream has none yet).

The fork's purpose is to contribute (its GitHub description, the user's words: "Planning to make contribution to the
project."). Upstream has published nothing on how. Until these are answered, the skill `send-upstream` asks the user at
each step.

Questions for the user (they may have agreed some of this with the upstream author):
1. **Licence.** Upstream has no licence file and GitHub shows none, so its code is all rights reserved by default.
   Under which terms do our changes go in, and may code from elsewhere (MediEvil's port, other open projects) go in at
   all?
2. **Form.** Pull requests against `main`, patches, or something else? One change per pull request? With an entry in
   upstream's `docs\STATUS.md` in its style?
3. **Whose words.** May an agent draft pull request and issue texts, or are they the user's own? Is AI-assisted work
   to be marked?
4. **Our tools.** The fork's description promises "a set of tools that will aid further optimization": which of ours
   (kb `tools/capture`, `tools/etw`, `tools/renderdoc`) are meant for upstream, and where would they live there
   (`tools\bench`)?

## Ruled out

None yet.

## Evidence

- `gh api repos/dodoflump/K2XPC`: `license: null`, created 2026-12-19, 4 forks; `.github` holds only `FUNDING.yml`
  (2026-12-22).
- Upstream's commits are whole releases, `v1.0` to `v1.0.7` from 2026-12-20 to 12-22, by one author.
- 2026-12-22: upstream's `v1.0.7` commit (`b3bdb39`) ends with "Co-Authored-By: Claude Opus 5.6": upstream itself works
  with an AI assistant, which bears on question 3.

## Timeline

- 2026-12-22: opened while setting up the knowledge base.
- 2026-12-22: the user: our changes take upstream's licence; settled when the first pull request is near.
