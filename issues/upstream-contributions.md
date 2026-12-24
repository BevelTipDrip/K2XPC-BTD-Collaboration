---
id: upstream-contributions
kind: issue
title: "How changes go to upstream K2XPC: licence, rules, form, whose words"
state: open
opened: 2026-12-22
updated: 2026-12-24
cards:
  - "[[game-stamp-pycache]]"
  - "[[ray-split]]"
  - "[[frames-ahead]]"
  - "[[list-halves]]"
docs:
  - data/upstream-first-2026-12-24.txt
---
## Now (2026-12-24)

**The aim of all our work (the user, 2026-12-23):** "I don't plan to maintain my own version of this, I really just want to submit PRs upstream that improve
performance. The only way I'd take over developement is if it was abandoned." So `main` stays upstream's, and what counts is a clean branch from
`upstream/main` for each improvement, small, with its measurements.

**Ready on this PC, not pushed** (branches `to-upstream/*`, one commit each from 1.0.9, no Card lines; checkout `<workspace>\K2XPC-upstream` with a package for each in `build\package\<name>`). [Data](../docs/data/upstream-first-2026-12-24.txt):

| Branch | What | On plain 1.0.9 |
|---|---|---|
| `game-stamp` | the stamp of the game code leaves out Python's byte code ([[game-stamp-pycache]]) | before: a fresh copy of the same package counts as stale; now the same stamp. A fix, nothing to measure |
| `aside-default` | upstream's own switch `KZ_ASIDE`: 1 as the default while the post effects are on the GPU, which was the reason for 2 | smoky, four runs each: frame to frame p99 3.55 to 2.16 ms (every run better than any without), 1 % low 103 to 111, average 147 to 143 fps. **Kept to six cores: average 106 to 122, 1 % low 77 to 91** |

**Not to be sent by themselves** (branches `frames-ahead`, `list-halves`): on plain 1.0.9 both gain nothing (two pairs each); 1 % low 88 and 114 fps without, 101 and 111 with [[frames-ahead]]; 112 and 102 without, 83 and 103 with
[[list-halves]]. They pay once the main thread waits less. **What was measured on top of our other changes says nothing about a change by itself: each goes through plain upstream code, with those before it in the chain, first.**

**The chain, in the order in which each showed its gain on top of the ones before:** `KZ_ASIDE=1`; [[ray-split]]; [[lights-early]]; [[ray-memory]] (needs ray-split); [[particle-feeders]]; [[frames-ahead]]; [[skin-native]]; [[list-halves]];
[[queue-stages]] and [[decals-first]] with [[particles-before]]; [[tick-spread]]. Beside it, by themselves: [[log-memory]], [[plain-jump]]. All after `KZ_ASIDE` wait for the user's play test and other levels. Proposed: one at a time, the next when
upstream has answered.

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
- 2026-12-24: the user, on the first three branches: "you can stage everything in advance". Two branches ready, two found not to stand alone.
