---
name: change-card
description: Make a code change to the K2XPC fork the project's way - read the cards that cover the code first, then commit the code with a Card line and write or update its card in the knowledge base. Use before editing code in <workspace>\K2XPC-BTD-Collaboration, when committing it, and when a change is rejected or reverted.
---

# A code change and its card

`kb.py` below is `py -3.14 kb/tools/kb.py`. Formats: `kb/changes/README.md`,
`kb/docs/commits-and-branches.md`. From the original knowledge base's skill (copied 2026-12-22).

## Before editing

1. `kb.py file <path>` for each file; read the invariants. `kb.py find <topic>` for earlier attempts, also rejected ones.
2. Upstream's side: what its docs say about this code (`docs\*.md` in the code; STATUS.md is dated) and its
   conventions (`docs\ARCHITECTURE.md`: fail loudly, never a silent stub).
3. If the change would break an invariant, stop and tell the user first.
4. Say what you will change and wait for the answer, unless the user already asked for exactly that.
5. If a hook declines an edit with notes, read them, then repeat the identical edit if it still fits.

## After the code works

1. The card: a follow-up to an existing change updates that card; new behaviour gets `kb.py new card <area> <id>`. Fill
   the front matter (`files` and `symbols` decide when the hooks show it; `settings` the `KZ_*` switches it adds) and
   every section. `digest` is the one thing to know before touching this code. Evidence names the build, the settings,
   the spot and the lows.
2. Commit the code on its branch: one change, subject at most 72 characters, `Card: <id>` in the last paragraph.
3. Update the work item (`issues/<id>.md`): Now, Evidence, Timeline, `updated:`, `cards:`.
4. Save the notes with `kb/tools/kb_save.py MESSAGE_FILE`: it rebuilds the lists, checks, commits and pushes. `SAVED` or `NOT SAVED: <why>` is its last line; correct what it names, do not bypass it.
5. The notes are pushed without asking (AGENTS.md). **Code: ask before every push**, the fork is public.

## Rejected or reverted

Keep the card: `status: rejected` or `reverted`, a digest saying why and what not to retry, a dated History entry.
