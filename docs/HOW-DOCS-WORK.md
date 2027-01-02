# How the project's documentation works

Where knowledge lives, and which source wins when two disagree. Update this page whenever the system changes.
Set up 2026-12-22 as a copy of the original knowledge base (another of the user's projects, private: the workspace's CLAUDE.md names it) (the user: "I want to implement the exact same system of
documentation for this K2XPC fork project"); the differences are at the end.

**Where it is:** branch `kb` of the fork's repo, checked out once at `<workspace>\kb\`. It shares no
history with the code, so every code branch reads this one copy and no doc ever travels with a commit to upstream.
Paths below are relative to this folder.

## Where each kind of knowledge lives

| What | Where | Canonical for |
|---|---|---|
| Cards, one per change to K2XPC | `changes/<area>/<id>.md`; format: [changes/README.md](../changes/README.md) | what a change does, what must stay true (Invariants), what was tried and rejected |
| Work items, one per feature, bug or question | `issues/<id>.md` (Now, Ruled out, Evidence, Timeline) | where the work stands, and what the user decided |
| Work queue | [queue.md](queue.md), generated from the work items | what is next; the user sets the order (`order`) |
| Card index | [changes/INDEX.md](../changes/INDEX.md), generated | finding a card |
| **For people outside** | [PERFORMANCE.md](PERFORMANCE.md) (the branch's [README](../README.md) points there): text by hand, tables from the cards' `chapter`, `plain` and `gain`, made by `kb.py index`; which switches are in use comes from `runtime/src/defaults.cpp` of our current line (`code_line` in `kb.json`) | showing the work to upstream and others; no jargon of ours |
| Landmines | [changes/LANDMINES.md](../changes/LANDMINES.md) | past results that may be wrong, traps not yet acted on |
| Plans, studies, designs | `docs/plan-*.md`, `study-*.md`, `design-*.md` | the reasoning and evidence behind a decision |
| How the delay from input to screen is to be compared | [latency-test-plan.md](latency-test-plan.md) | before measuring or judging delay: the marks, the variants, what makes a figure wrong |
| The author's word on using his source | [licence-statement.md](licence-statement.md) | upstream has no licence file; what he wrote in public, with link and time |
| The current version: branch, packages, how to start and measure it | [START-HERE.md](START-HERE.md), "Current state" | what the user has; [setup-all-native.md](setup-all-native.md) is the setup of 2026-12-29, kept as a record |
| How our own work is reviewed: at each save, at the end of a day, before a release | [review.md](review.md) | made 2027-01-02 |
| What is open, in one list | [open-threads.md](open-threads.md) | threads from cards and data files too; a thread with a work item only points to it |
| **Saves and routes for test runs**, and how runs are compared | [test-scenes.md](test-scenes.md) | which are known good, and what each is for: look there before a run |
| Our build on the Steam Deck | [steam-deck.md](steam-deck.md) | building it for Linux, copying it there, its switches |
| Commits, branches, upstream releases | [commits-and-branches.md](commits-and-branches.md) | how code and docs are committed; the notes are saved with `tools/kb_save.py` |
| Build, run, test, disk layout | [building-and-tools.md](building-and-tools.md) | commands, paths, what this PC has |
| Upstream's own docs | `docs\*.md` in the code (ARCHITECTURE, BUILD, STATUS, RENDERER, ...) | how upstream's code works and what upstream measured; STATUS.md is upstream's dated log |
| Run data | `docs/data/` (small logs); large files where [building-and-tools.md](building-and-tools.md#disk-layout) says | raw evidence |
| Procedures | `skills/` (linked as `.claude\skills`) | step-by-step routines an agent follows |
| Our tools | `tools/` (the kb's), `tools/capture/` and `tools/etw/` (from MediEvil: [study-medievil-tools](study-medievil-tools.md)) | each tool's usage is in its head comment |
| Agent memory | the `memory\` folder of this workspace's project under `%USERPROFILE%\.claude\projects\` | the user's preferences for how to work; not project facts |
| Entry point | [START-HERE.md](START-HERE.md) | current state, pointers |

When sources disagree: the code beats every document (then correct the document); a card's dated History beats a plan
or study; a work item beats a plan on what is next. Upstream's docs describe upstream's code at the commit they come
with: after one of our changes, the card wins for what it changed.

## Writing rules

- **One place per fact.** Other pages link to it.
- **History is dated** and uses the status words: **found** (a problem seen, nothing changed), **confirmed** (the file
  and line, or the log and line, named), **built** (compiles, not run), **run** (where, on which build, what it
  showed), **verified** (the user confirmed it, quoted). Never "fixed" alone.
- When a later result overturns an entry, mark the old one `(overturned <date>: <where>)`. Never leave it standing.
- **Every code change gets a card or a card update**, and its commit a `Card: <id>` line.
- Rejected attempts keep their cards, so nobody repeats them without knowing why they failed.
- Tag a claim that was not checked: `[inferred]`.
- A decision of the user's goes into the card or work item, with the date.
- Performance results name the build, the settings, the spot, the frame limit, and the lows (1 % / 0.1 %, longest
  frame), not only the average.

## How an agent gets the right context

Claude Code hooks (`<workspace>\.claude\settings.json` runs `tools/kb_hook.py`):

- **Reading a code file** that cards cover, with the Read tool or from the shell: a summary of those cards, once.
- **The first edit of a function that cards cover**, with the Edit tool or a shell command that names the file:
  declined once, with the cards' notes. Read them, then repeat the identical edit.
- **A script that changes a carded file without naming it**: the notes arrive right after the command.

A hook sees a card only through its `files:` and `symbols:`, so keep those right. Any error lets the call through. Log:
`%LOCALAPPDATA%\k2xpc-kb\hook.log`; if it shows no reads or edits while code is being changed, the hooks are being
bypassed. Off: `KB_HOOK_OFF=1`, or a file named `off` in that folder. With no cards yet the hooks only announce
themselves at the start of a session.

Git hooks (`tools/git_hooks.py install`, installed 2026-12-22): a code commit without a `Card:` line gets a warning; a
commit here rebuilds the index and the queue, and is stopped when `kb.py check` finds errors.

## Looking things up

`py -3.14 kb/tools/kb.py` with `file <path>`, `at <file>:<line|symbol>`,
`why <file>:<line>`, `show <id>`, `find <text>`, `log <id>`, `commit <hash>`, `new card|issue ...`, `check`, `index`,
`drift`, `incoming <ref>`. Its head comment explains each. Tests: `py -3.14 tools/test_kb.py`.

Upstream's switches and tools are found in its code and docs, not remembered: the native-diagnostics skill.

## What differs from the original, and why

| Here | The original | Why |
|---|---|---|
| Tools say "upstream", and the test takes its paths from `kb.json` | its upstream's name in the tools | One copy of the tools serves any fork; the original is read only |
| Upstream's docs in the code are a source of their own | its upstream's docs are not part of the work | Upstream keeps its design notes and a dated log (STATUS.md) beside the code |
| Skills and capture tools from MediEvil (`skills/`, `tools/capture`, `tools/etw`) | not needed there | Performance work is this fork's purpose (the fork's GitHub description) |
| `send-upstream`, with upstream's rules still to be learned | a skill for its upstream's published rules for AI tools | Upstream publishes no rules and no licence (2026-12-22) |
| `tools/build.sh`, Git Bash, upstream's steps in order | a build script | Upstream builds from Git Bash (`env.sh`); `docs\BUILD.md` leaves out the SPU and shader steps |
| No branch files, owners, handoffs or CI check | the same | They serve a team; add them if people join |
