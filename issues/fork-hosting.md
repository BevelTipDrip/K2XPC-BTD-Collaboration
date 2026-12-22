---
id: fork-hosting
kind: issue
title: "Where the fork's branches go: kb on the public fork, with nothing private in it"
state: done
opened: 2026-12-22
updated: 2026-12-22
cards: []
docs:
  - commits-and-branches.md
---
## Now (2026-12-22)

**Decided** (the user, 2026-12-22): "as long as there's no private information, you can push it to a branch on the same
fork on my github." Branch `kb` goes to `origin` as `kb`. Before the first push: the user's name taken out of every
path in the kb (`<workspace>`, `%USERPROFILE%`; `kb.json` names the code by a relative path), and the repo's commit
address set to GitHub's no-reply one (`git config user.email`, this repo only); the two commits made before were
made again with it, so no earlier version holds the name or the address. Left for later: a backup, and pushing work
branches (each with a go).

Before that:

`origin` is github.com/BevelTipDrip/K2XPC-BTD-Collaboration, a **public** fork of dodoflump/K2XPC (`gh repo view`,
2026-12-22). It holds `main` only, equal to upstream's 1.0.6. Branch `kb` exists only on this PC; nothing of ours is
pushed.

Questions for the user:
1. Push `kb` to the public fork (it would publish the work items, cards and notes), to a separate private repo, or keep
   it on this PC only? MediEvil's kb went to its own repo.
2. A backup meanwhile (MediEvil mirrored to `H:\Backups`)? `H:\Backups` belongs to MediEvil.
3. Work branches: pushed to the public fork as they are made, or only when a pull request is ready?

## Ruled out

None yet.

## Evidence

- `gh repo view BevelTipDrip/K2XPC-BTD-Collaboration`: `isFork: true`, parent `dodoflump/K2XPC`, `visibility: PUBLIC`.

## Timeline

- 2026-12-22: opened while setting up the knowledge base.
- 2026-12-22: decided by the user: `kb` to the fork, with no private information.
