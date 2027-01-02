---
name: send-upstream
description: Prepare a change from the K2XPC fork for upstream (dodoflump/K2XPC on GitHub) - a pull request, an issue, a comment, or a reply to the upstream author. Use whenever the user wants to contribute, upstream, submit or report something to K2XPC, and before writing any text meant for upstream.
---

# Sending something upstream

Upstream is github.com/dodoflump/K2XPC (public). This fork, github.com/BevelTipDrip/K2XPC-BTD-Collaboration, is public
too. Written 2026-12-22 in place of the original knowledge base's skill for its upstream, which has published rules for
AI tools; upstream K2XPC has none. What is known and what is not: work item [upstream-contributions](../../issues/upstream-contributions.md).
Read it first; it wins over this page. **Since 2026-12-29 the open pull requests (150 to 155) stay as they are, and nothing new goes upstream unless the user asks for it.**
**2027-01-02: they are withdrawn, and the user plans no new one for a while. A new one would first need our line moved to the then newest upstream release.**

## Known (2026-12-22, looked through 2027-01-02)

- No licence file and no licence on GitHub (still so on 2027-01-02), no CONTRIBUTING, no rules for AI-assisted work. What the author wrote in public on using his source, and on code written with Claude:
  kb `docs/licence-statement.md` and the work item. Without a licence, code
  from elsewhere must not go into a change for upstream unless the user and upstream agree on it.
- Upstream's own commits are whole releases ("K2XPC 1.0.6" with a long body), and every change is written up, dated,
  in `docs\STATUS.md`, with what was measured and what was not tried.
- The author on contributions (pull request 133): smaller parts, and "Anything that changes how the game looks needs to be a menu option that's off by default." Parts that ask players to build the game code again are unwelcome.
- Nothing of the game goes up (upstream's rule, `docs\ARCHITECTURE.md`): no recordings (`.kzc` holds game data), no
  F9 bug reports, no pictures of the game unless the user decides otherwise for that one.

## Ask the user first

- **Every action on GitHub needs the user's go, each time:** a push, a pull request, an issue, a comment, a review.
  Show the text and the diff first.
- Whose words: the user decides whether text for upstream is theirs, drafted for them, or written by an agent and
  marked as such. Until they say, draft nothing as if it were theirs.
- What upstream wants (form of a contribution, its docs, whether a `Card:` line may stay): ask the user, who may have
  agreed it with the upstream author; record the answer in the work item, dated.

## What you may do

1. Check that the problem still exists on `upstream/main` (`git fetch upstream`): upstream releases often.
2. Check the origin of every line: ours, or upstream's own. Anything else waits for the licence question.
3. Branch `to-upstream/<topic>` from `upstream/main`; bring over only this change, without our other changes.
4. Follow upstream's conventions (`docs\ARCHITECTURE.md`, the style of the file you touch); run upstream's suites
   (`tests\*\run.sh`) and, for a performance change, `tools\bench\sands.py` before and after, with the user's go.
5. Show the user the diff, the results, and the text; they decide what goes.
6. Record it on the card: `upstream: submitted <url>`, later `accepted <version>`, and in its History.
