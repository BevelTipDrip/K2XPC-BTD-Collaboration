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
  - "[[lights-early]]"
  - "[[ray-memory]]"
  - "[[particle-feeders]]"
  - "[[skin-native]]"
  - "[[main-waits]]"
docs:
  - data/upstream-first-2026-12-24.txt
  - data/series-2026-12-24.txt
  - data/ladder-2026-12-24.txt
---
## Now (2026-12-24)

**The aim of all our work (the user, 2026-12-23):** "I don't plan to maintain my own version of this, I really just want to submit PRs upstream that improve
performance. The only way I'd take over developement is if it was abandoned." So `main` stays upstream's, and what counts is a clean branch from
`upstream/main` for each improvement, small, with its measurements.

**The user, 2026-12-24:** "If our patches are dependent on reach other to improve performance, we should have more of it and send them together. Even if they're separate PRs, we should maybe note of it and explain why."

**Ready on this PC, not pushed** (checkout `<workspace>\K2XPC-upstream`; clean code: no recorder, no checking modes, no Card lines; on by default but for step 6):

1. **The series**, branches `series/1-aside-default` to `series/9-address-check`, nine commits on plain 1.0.9, each built and through the suites (0 failed), each with its numbers and what it needs. [Data](../docs/data/series-2026-12-24.txt).
2. **`to-upstream/game-stamp`**, by itself ([[game-stamp-pycache]], [data](../docs/data/upstream-first-2026-12-24.txt)).

Smoky view, mean of two or more runs, from step 6 on with `KZ_FRAMES_AHEAD=2`:

| | Step | Average | 1 % low | 0.1 % low | Frame to frame p99 |
|---|---|---|---|---|---|
| | plain 1.0.9 | 144 | 96 | 84 | 3.64 ms |
| 1 | `KZ_ASIDE=1` as the default (upstream's own switch) | 140 | 108 | 97 | 2.44 |
| 2 | [[ray-split]] | 143 | 119 | 110 | 1.87 |
| 3 | [[lights-early]] | 162 | 128 | 117 | 2.09 |
| 4 | [[ray-memory]] | 170 | 131 | 118 | 2.52 |
| 5 | [[particle-feeders]] | 188 | 134 | 121 | 3.29 |
| 6 | [[frames-ahead]] (off by default: a frame of delay) | 191 | 145 | 128 | 2.50 |
| 7 | [[skin-native]] | 186 | 145 | 130 | 1.96 |
| 8 | [[list-halves]] | 214 | 147 | 128 | 2.94 |
| 9 | [[main-waits]], the address check | 219 | 175 | 155 | 1.68 |

- Kept to six cores: average 105 to 189 fps, 1 % low 70 to 145. Without frames ahead the whole gives 216 fps, 1 % low 146.
- **Steps 6, 8 and 9 show no gain by themselves on plain 1.0.9** (two pairs each): each wait hides the next. The ladder on `work` ([data](../docs/data/ladder-2026-12-24.txt)) showed the same order, up and down. The clean series first fell behind it
  from step 5 on, which is how step 9, always on in `work`, was found to matter.
- **One pull request with nine commits**, proposed: from a fork, separate ones would each show all the changes before them.
- A second round, for later: [[decals-first]] with [[particles-before]], [[queue-stages]], [[tick-spread]] (ladder: 218 to 236 fps, the limit; 1 % low 171 to 194). They reach deepest into the transfers and the command queue.
- Drafts of both texts, for the user to edit: `K2XPC-upstream\build\pull-requests.md` (not in git). For the user's play test of exactly this code: `tools/k2xplay.py`.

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
- 2026-12-24: the series of nine, measured step by step; the first plan (single branches) given up, as three of the nine do nothing alone.
