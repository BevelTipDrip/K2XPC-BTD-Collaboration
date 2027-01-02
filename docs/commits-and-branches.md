# Commits and branches

## Two kinds of commit, never mixed

| | Code commit | Docs commit |
|---|---|---|
| Where | a code branch in `<workspace>\K2XPC-BTD-Collaboration` | branch `kb`, in `<workspace>\kb` |
| Contains | code, tests and resources only | cards, work items, docs, our tools |
| Message | subject, body, a `Card:` line | a plain subject; no `Card:` line |
| Check | a warning when something is missing | stopped when `kb.py check` finds errors |

A code commit therefore stays clean enough to send upstream, and a card can be corrected without touching code.

## A code commit

One change per commit, and each one builds. Subject at most 72 characters, a blank line, a body wrapped at 75 that
says what changed and why, with the numbers that show it.

```
Surfaces: load only what no surface holds

The pause menu's blurred backdrop is a row of small pictures that
overlap in guest memory; each partial overlap reloaded all of them.

Card: load-around
Co-Authored-By: ...
```

- `Card: <id>`, or several: `Card: a, b`. For a commit that needs no card: `Card: none (<reason>)`.
- It must be in the **last paragraph**, with the other `Key: value` lines, or git does not read it as a trailer.
- **Never write a commit's hash into a card.** `kb.py log <id>` finds the commits, also after a rebase or cherry-pick.
- Upstream's own commits are whole releases ("K2XPC 1.0.6" with a long body). What upstream wants from a contribution
  is not known yet: [upstream-contributions](../issues/upstream-contributions.md).

Order of work: write the code, write or update the card, commit the code, commit the card. The two can be minutes
apart; `kb.py check` reports a commit that names a card which does not exist.

## Saving the notes

`py -3.14 kb/tools/kb_save.py MESSAGE_FILE` does all of it: lists, check, a scan for private words, commit, push, and a look at the fork. Its last line is `SAVED <hash>` or `NOT SAVED: <why>`: **read that line before saying
that something is saved** (2027-01-01: three commits were refused by the check and nobody saw it). Some 10 seconds; it took 5 minutes while the check asked git once for every name and branch. Only one save at a time.
`kb.json`'s `code_line` names the branch that is our current line: the check compares the cards with it, and PERFORMANCE.md takes from its `runtime/src/defaults.cpp` what is on by itself. When the line goes on in another
branch, set it (the check says so).

Commit at each tested milestone. Ask before every push of code; `kb` is pushed without asking (AGENTS.md).

## Branches

| Branch | What | Rewriting it |
|---|---|---|
| `main` | upstream's `main`, nothing of ours | never |
| `work` | everything we try and measure, on top of `main`; the player package is built from it. Not a version for others | never once pushed |
| `feature/<topic>`, `fix/<topic>` | one piece of work, from `work`, merged back and deleted when it is done | fine until pushed |
| `to-upstream/<topic>` | one change for upstream, from `upstream/main`, without our other changes | fine until a pull request uses it |
| `kb` | the knowledge base; no code | never |

Remote `origin` is the fork on GitHub, github.com/BevelTipDrip/K2XPC-BTD-Collaboration, **public** (2026-12-22): it holds
`main` (upstream's 1.0.7 since 2026-12-22) and `kb`. Pushing a branch there publishes it. `main` and `work` are there
(2026-12-23). Before each push, check that nothing of the game
goes up (AGENTS.md).

**Since 2026-12-23** (the user's go): the user wants pull requests upstream, no version of their own ([upstream-contributions](../issues/upstream-contributions.md)). `main`
and `work` are on the fork. The nine older `feature/` branches lie one on top of the other and are all contained in `work`; they stay on this PC until the user says to
delete them.

Merge a finished branch into `work` with a merge commit (`--no-ff`) when it has several commits, or fast-forward when it
has one.

## Taking in an upstream release

Remote `upstream` is github.com/dodoflump/K2XPC; its push address is `DISABLED` on purpose. Releases are tags (`v1.0`
to `v1.0.7` on 2026-12-22) and each is one large commit on `main`: 1.0 to 1.0.7 came within three days
(2026-12-20 to 12-22), so expect them often and expect conflicts.

1. `git fetch upstream --tags`.
2. `kb.py incoming upstream/main` (or the tag): the cards on files the release changes. Read their invariants.
3. Merge it into a branch from `main`, build, run upstream's suites (`tests\*\run.sh`), then merge into `main`. Merge,
   not rebase: `main` is long-lived.
4. Re-check those cards and set `checked:`. A release may change what a card's code relies on without touching its
   files: read upstream's STATUS.md entries of that release too.

## Sending a change upstream

The card's `upstream:` says where it stands: `no`, `candidate`, `submitted <url>`, `accepted <version>`. Follow the skill
`send-upstream`.
