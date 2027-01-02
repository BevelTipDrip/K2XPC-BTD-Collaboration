---
id: deck-black-after-tests
kind: issue
title: "Steam Deck: a black picture stays on the screen after our test runs, and it does not go to sleep"
state: open
priority: high
opened: 2027-01-01
updated: 2027-01-02
cards: []
issues:
  - "[[deck-pacing]]"
docs:
  - test-scenes.md
---
## Now (2027-01-01): found, and it was our keep-awake process

From the Deck's log of that session ([[deck-pacing]]; read with the user's go, kept on this PC):
1. 01:38:27 a test run starts. The Deck has been idle for its 15 minutes, and 01:38:29 Steam begins to put it to sleep ("Closing timeline on system suspend").
2. 01:38:31 the sleep is refused: "BlockedByInhibitorLock: Operation denied due to active block inhibitor". That was our `systemd-inhibit --what=sleep:idle`.
3. From then on Steam never tries again: no sleep, no further refusal in the log, although the power button is pressed at 02:41, 02:42, 03:33 and 04:34, the last time with nothing of ours left that blocks.
4. 04:34:46 powered off, in order: every service was ended properly.

It is the only refused sleep of that session; two sleeps before it (22:41, 23:12) went well.
**So Steam stays half asleep once it is refused.** That the black picture is the one it covers the screen with when it goes to sleep is [inferred]: it fits the time and that our runs went on beneath it, and that `gamescopectl screenshot` showed only the game.

Done: `deckrun.py` blocks sleep no more (the Deck's own copy is the old one until `k2xdeck.py setup` before the next series); `k2xdeck.py run` refuses without `K2X_DECK=agreed`. The user does not want the sleep timer off for it (2027-01-01, evening): they are told when it has to be woken, and `k2xdeck.py run .. --wait 7200` (or `k2xdeck.py wait`) finds it awake. A run is some 2 min: the Deck may fall asleep between two.

**2027-01-02:** some 25 runs were made there between 2027-01-01, 18:56 and 2027-01-02, 00:36 ([data](../docs/data/bridge-main-thread-2027-01-01.txt)). Whether the black picture came back is not written down. **To close this: the user's word that the Deck sleeps and wakes as it should after them.**

## Ruled out

- That it was only the dimmed screen: said by an agent at 02:45 from `gamescopectl screenshot`, which showed the game. That picture is put together anew by gamescope and does not show what is on the panel. Never take it as proof of what the user sees.

## Evidence

- 02:45 (02:32 to 02:58: runs of upstream's 1.3.1, `--program uprel`): the user sees black; the game runs (481 % processor), frames are handed over, present-wait says they are shown, brightness 3,907 of 600,000, the panel on.
- All runs from 01:11 to 02:58 ended by themselves with status 0, and Steam saw each of them end.
- 01:38:31, the Deck's log: Steam wants to sleep and is refused because of our `systemd-inhibit`. One of ours with a 90-minute timer began at 02:32.
- 01:44: after pk-on2 the game had ended, but the wrapper of the test app (`K2XPC-BTD-test-x86_64.AppImage`, started by Steam) stayed; ended by hand.
- 04:19: no game, no `SteamLaunch`, nothing of ours that blocks sleep, brightness still 3,907. A dead mount of the release's AppImage (`/tmp/.mount_K2XPC-haKkeP`, "Transport endpoint is not connected") was left and taken down. 04:28: still awake.

## Timeline

- 2027-01-01: opened. The user had to switch the Deck off by force.
- 2027-01-01, 04:45: cause found in the log.
