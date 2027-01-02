---
name: wrap-up
description: End a work session on the K2XPC fork so the next one can start from the knowledge base alone - update work items, cards and START-HERE, check, and commit. Use when the user says "wrap up", "we're done for today" or switches to another topic, and before a context is likely to run out.
---

# Closing a session

Nothing learned may live only in the conversation. Skip a step only when nothing changed for it. From the original
knowledge base's skill (copied 2026-12-22). `kb.py` is `py -3.14 kb/tools/kb.py`.

1. **Work items** touched: `## Now` says where it stands and the one concrete next step; new evidence with its source;
   a dated Timeline line; `state` and `updated`. `Now` stays under some 15 lines: what was there goes below under "Before (date)". A problem found on the way gets its own item (`kb.py new issue <id>`).
2. **Cards**: every code commit has one (`kb.py check --list`), with evidence and pitfalls from this session.
3. **Traps** not yet acted on: `changes/LANDMINES.md`. Dead ends: the card or the item's "Ruled out".
4. **START-HERE**: "Current state" (branch, which version the user has, how to start and measure it, which items are running) and any decision the user made, dated. When the line goes on in another branch: `code_line` in
   `kb.json`, too. What is left open and has no item: one line in `docs/open-threads.md`.
5. **Captures and run data**: small logs that a page quotes go to `docs/data/`; large ones stay where they are and the
   page names the path. Nothing of the game in either.
6. Commit the code and `kb` (separately). The notes: `kb/tools/kb_save.py MESSAGE_FILE`, which also pushes them, without asking (AGENTS.md); read its last line. **Code: ask before every push.**
7. Tell the user in a few lines: what changed (with status words), what is next, what waits on them.

Absolute dates only. "Verified" only when the user said so in this session; quote them.
