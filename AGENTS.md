# K2XPC fork: instructions for every agent session

- **First read `kb/docs/HOW-DOCS-WORK.md`, then `kb/docs/START-HERE.md`**: where each kind of knowledge lives, the
  current state, where the code is, the work queue.
- **`<workspace>`** is the folder that holds this kb, the code checkout and `Game Files` (`%USERPROFILE%\Killzone II PC`
  on this PC). Run `kb/tools/*.py` from there.
- **Code:** `<workspace>\K2XPC-line` has our current line checked out (the user's fork of dodoflump's K2XPC); which branch that is, and which version
  the user has: `docs/START-HERE.md`. `<workspace>\K2XPC-BTD-Collaboration` is the main checkout, with the game code, saves and older builds.
  **Docs:** this folder, `kb\` (branch `kb` of the same repo). Code is committed on code branches, docs only here:
  [commits-and-branches](docs/commits-and-branches.md). Upstream's own docs (`docs\*.md` in the code) describe
  upstream's code; read them, and leave them to upstream unless a change meant for upstream needs them.
- **Ask the user for an explicit go before:** any push, tag, release or publication; a pull request, issue or comment on
  GitHub, upstream's or the fork's; creating a repo or changing who can see one; deleting or overwriting work. A go
  covers that one action, not the next. **Not for branch `kb`**: commit and push it to the fork without asking (the user,
  2026-12-23: "I meant to say "don't have to" for KB commits/pushes."), after the check for private things below. Code
  changes: ask before making them.
- **The aim is pull requests to upstream that improve performance, not a version of our own** (the user, 2026-12-23): keep each change small and
  separable: [upstream-contributions](issues/upstream-contributions.md).
  **Since 2026-12-29:** the open pull requests (#150 to #155) stay as they are and are not moved to new releases. The base of further work is our own branch (`setup/all-native-2026-12-29` and what follows it), with single corrections taken over from upstream where they are worth it (asked in these words,
  the user: "Yes, carry on like that"): [upstream-contributions](issues/upstream-contributions.md).
  **Since 2027-01-02:** nothing is made for upstream until the user asks; the pull requests #150 to #155 are withdrawn (the user: "I don't plan on doing that for awhile").
- **The fork is public** (github.com/BevelTipDrip/K2XPC-BTD-Collaboration), and branch `kb` goes there too (the user,
  2026-12-22: "as long as there's no private information"). Nothing private in git or these docs: no names, e-mail
  addresses or user paths (write `<workspace>`, `%USERPROFILE%`); commits use GitHub's no-reply address (this repo's
  `user.email`). Check what goes up before each push: [fork-hosting](issues/fork-hosting.md).
- **Nothing of the game goes into git, these docs or an upload** (upstream's rule, `docs\ARCHITECTURE.md`): no code,
  data, shaders, pictures, sound or decrypted files of the game, nothing from `generated\`, `gamedata\`, `reference\`
  or `<workspace>\Game Files`. Measurements and our own logs are fine.
- **What the work is for** (the user, 2026-12-23): "In general, we are looking to reduce GPU time, CPU time, and to remove the frame to frame
  interdependence of data between the two. Broadly, you could say we want to hide the latency of VRAM<->SYSRAM transfers, stop reads/writes from
  stalling the render pipeline, and increases saturation of the GPU/CPU so their time is spent doing real work, not waiting."
- **Every game launch needs the user's explicit go**, asked for that launch, windowless ones too: the `tools\bench\*.py`
  drivers, and the suites that run the game's code (`tests\services`, `tests\spurs`). The user, 2026-12-22: "Yes
  windowless runs need permission, because if it's a performance check or and kind of troubleshooting, background
  work could disrupt it and skew the results."
  Exception (the user, 2026-12-23: "Yes you can."): `tools/k2xauto.py` may start the game by itself **while the user has said that the PC is
  free**, until they say stop; ask again in a new session.
  One change per launch; no builds, exports or other heavy work while the user plays, measures or troubleshoots.
- Two plausible readings of a request: ask, naming them. Propose a change before coding it.
- Report what was measured and what is inferred separately. Status words: found / confirmed / built / run /
  **verified** (the user confirmed it, quoted). Never "fixed" alone.
- After a context compaction: a short status and what is missing, before searching to rebuild it.
- Never state this project's history from memory: look it up (`kb.py show <id>`, `find <text>`, `why <file>:<line>`).
- **Read only** (the user, 2026-12-22: "Don't modify those projects, they should be treated as read only."):
  `%USERPROFILE%\MediEvil`, and the private project the workspace's `CLAUDE.md` names (that file stays on this PC;
  never name or describe that project here or in anything pushed). Do not run their scripts in place (Python leaves
  `__pycache__` there): copy what is needed into this kb ([study-medievil-tools](docs/study-medievil-tools.md)).
