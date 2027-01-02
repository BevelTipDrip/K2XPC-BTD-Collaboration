# Cards: one per change to K2XPC

What a change does, the code it touches, **what must stay true for it to work (invariants)**, how it interacts with
other changes, the evidence, and what went wrong before. Rejected and reverted attempts keep their cards.

[INDEX.md](INDEX.md) lists them all (generated). Make one with `kb.py new card <area> <id>`; commit it here, on branch
`kb`, and name it in the code commit: `Card: <id>`
([commits-and-branches](../docs/commits-and-branches.md#a-code-commit)).

## Format

`changes/<area>/<id>.md`: the file name is the id, in lower case. The front matter is flat YAML in the form Obsidian
writes: lists one item per line, links to other records as `"[[id]]"`.

| Key | Value |
|---|---|
| `id` | short and unique (`load-around`) |
| `title` | one line: what it does, mechanism first |
| `digest` | at most 160 characters: the one thing to know before touching this code. For a rejected change: why, and what not to retry |
| `chapter` | the part of [PERFORMANCE.md](../docs/PERFORMANCE.md) it belongs to, by what was wrong; the list is in `kb.json` |
| `plain` | for that page, to somebody who does not know our notes: what was wrong and what changed, in one to three short sentences, no function names |
| `gain` | for that page: what was measured, in a few words; `none: why` for what did not work, `-` for a tool |
| `area` | the folder; the areas are listed in `kb.json` |
| `status` | `active`, `diagnostic`, `rejected` (tried, not kept), `reverted` (code gone), `superseded` (with `superseded_by`), `chore` (no behaviour of its own) |
| `default` | what **our builds** do by themselves: what the table in `runtime/src/defaults.cpp` of our line sets, or the source where a switch is on there. `on`: on Windows and Linux; `mixed`: on one of them only (say which under Interactions); `off`: only when somebody sets it or chooses it in the menu, and for code that is not in our line. It does not say what a build without that table does. `kb.py check` holds it against the table |
| `origin` | `ours`, or where the code came from, with its licence: `<repo> <commit> (<licence>)`. Upstream K2XPC publishes no licence (2026-12-22): see [upstream-contributions](../issues/upstream-contributions.md) before taking code in from elsewhere |
| `upstream` | `no`, `candidate`, `submitted <url>`, `accepted <version>` (sent to dodoflump/K2XPC) |
| `files` | the main files it changes, as paths in the fork |
| `symbols` | the functions, types or variables it adds or changes; each must occur in one of `files` |
| `confirm` | only while something is open that no measurement shows: `listen: ...`, `look: ...`, `play: ...`. Taken out when the user has answered, with their words in History. A question without an answer is not an answer |
| `settings` | the `KZ_*` environment variables, settings-file keys or menu options that **this card** adds or gives another default, the main one first. Another card's switch belongs in the text, not here |
| `tests` | tests that cover it, by name (upstream's suites in `tests\`, our own) |
| `docs` | pages under `docs/` |
| `issues` | the work items it belongs to |
| `depends_on`, `conflicts_with`, `supersedes`, `related` | other cards; the reason goes under Interactions |
| `checked` | date the card was last compared with the code. Not "verified": that word is the user's |

No commit hashes: `kb.py log <id>` finds the commits by their `Card:` lines.

Body, every section required except in a `chore` card (write "None." when there is nothing):

- `## What it does`: two to five lines, mechanism first.
- `## Invariants`: bullets, each one checkable in the code. The hook shows the ones that name the edited function, so
  name functions in them.
- `## Interactions`: other changes it needs, conflicts with or masks, and why. Upstream code it relies on.
- `## Evidence`: tests and runs with their numbers (build, settings, spot, frame rate, lows), what the user
  confirmed, quoted.
- `## History and pitfalls`: dated entries: what went wrong, what was tried and dropped.

Keep a card under about 60 lines; details go in the docs it links.
