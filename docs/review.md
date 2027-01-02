# Reviewing our own work

Made 2027-01-02, after three days with some 60 branches and 110 commits of notes (the user: "come up with a scheme to review the work
done, check that we didn't leave any effective verified fixes abandoned in a branch, and that all of our documentation is coherent").
What can be checked by a program is checked at every save. What needs reading has its time and its questions.

## 1. At every save: `kb_save.py` (some 7 s)

`kb.py check` holds the cards against the code of our current line (`code_line` in `kb.json`) and refuses the save if

- a card's `default` is not what `runtime/src/defaults.cpp` does (since 2027-01-02: 58 cards were wrong);
- a file or function that a card names does not exist, a link is dead, a digest is too long, a commit names a card that is not there;
- [PERFORMANCE.md](PERFORMANCE.md), the index or the queue are not as the cards make them.

It says so when the line has gone on in another branch. Read its last line: `SAVED` or `NOT SAVED`.

## 2. When a change is finished

1. The card: `default`, digest and gain as they are now. The digest is shown to whoever edits that code: a wrong one does harm.
2. The cards that are touched by it: does another card still say that it needs this, or does without it? `kb.py find <switch>` finds them.
3. How it was measured stands with the number: single run, pair, or in turns within one run ([test-scenes](test-scenes.md)). What a single
   pair on the Steam Deck shows is "to be confirmed".
4. What nobody has looked at, played or listened to goes to [open-threads](open-threads.md), not only into the card.
5. The line: `code_line` in `kb.json`, and the current state in [START-HERE](START-HERE.md).

## 3. At the end of a day: three commands (seconds)

| Command | Question |
|---|---|
| `py -3.14 kb/tools/kb.py left` | What is in no commit of our line, by card? An active card on that list is either forgotten, or its card is wrong. |
| `py -3.14 kb/tools/kb.py drift` | Which cards' files were changed by other commits since the card was last compared with the code? |
| `git worktree list`, and `git status` in each | Is anything uncommitted, or only in a folder that can go? |

## 4. Before a release, and after every few days of work: read it all

Three readers who did not do the work, each with its own question, read only, each told to try to refute what it finds before reporting it:

1. **Branches:** is a change with a proven gain, or a proven fix, missing from the line in any form? Start from `kb.py left`; compare by content (a switch, a function name),
   since a change that was written anew looks missing to git.
2. **Cards against the code:** digest, invariants and gain against the code and against the card's own later entries; gains without a source; two cards that say opposite things;
   what is on by itself and was never confirmed by the user.
3. **Pages, as somebody new:** from AGENTS.md on, does one get to the right branch, build and next step? Work items that are done and still open, instructions that contradict each other, private things.

Then the one who did the work checks the most harmful findings in the code, has the pages corrected, reads the difference, and brings the user what only the user can decide.

## First time, 2027-01-02

- **Branches:** no change of ours with a gain or a fix that was proven by then was left behind. 436 commits outside the line, nearly all older forms of what is in it.
  **One was missed in a way this review cannot see:** 72f9cf1 ("a new sound is asked for at once") stood on the list of `kb.py left`, as a try that had not helped against another fault. The same night the user heard the fault that it mends
  ([popping-sounds](../issues/popping-sounds.md)). So when a new fault turns up, look through `kb.py left` for it first.
- **Cards:** 58 with a wrong `default`; two digests that still asked for a switch that is off; one invariant (queue-drain) that described the faulty way the code had before.
- **Pages:** START-HERE was a week old and sent a new session to a build of 28 December; PERFORMANCE.md counted 58 changes in use, there were 88; a dozen finished work items stood open.
- **Saving the notes:** 5 minutes, and three refused saves that nobody saw. Now 7 seconds ([commits-and-branches](commits-and-branches.md)).
