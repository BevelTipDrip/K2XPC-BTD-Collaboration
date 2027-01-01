---
id: deck-black-after-tests
kind: issue
title: "Steam Deck: a black picture stays on the screen after our test runs, and it does not go to sleep"
state: open
priority: high
opened: 2027-01-01
updated: 2027-01-01
cards: []
issues:
  - "[[deck-pacing]]"
docs:
  - test-scenes.md
---
## Now (2027-01-01)

**No automated runs on the Deck until this is understood.** The user, 2027-01-01, after the comparison with upstream's 1.3.1: "The deck still wasn't able to sleep. The black screen issue I brought up earlier was real, it wasn't the brightness settings, there was some black image stuck on screen, but no game running. I had to force shut it down."

Next: with the Deck on and the user's go, read the log of the boot before the shutdown (`journalctl -b -1` from 01:30 on: gamescope, steam, amdgpu, suspend). Nothing is started there for it.

## Ruled out

- That it was only the dimmed screen: said by an agent at 02:45 from `gamescopectl screenshot`, which showed the game. That picture is put together anew by gamescope and does not show what is on the panel. Never take it as proof of what the user sees.

## Evidence

- 02:45 (02:32 to 02:58: runs of upstream's 1.3.1, `--program uprel`): the user sees black; the game runs (481 % processor), frames are handed over, present-wait says they are shown, brightness 3,907 of 600,000, the panel on.
- All runs from 01:11 to 02:58 ended by themselves with status 0.
- 01:38:31, the Deck's log: Steam wants to sleep and is refused because of our `systemd-inhibit`. One of ours with a 90-minute timer began at 02:32.
- 01:44: after pk-on2 the game had ended, but the wrapper of the test app (`K2XPC-BTD-test-x86_64.AppImage`, started by Steam) stayed; ended by hand.
- 04:19: no game, no `SteamLaunch`, nothing of ours that blocks sleep, brightness still 3,907. A dead mount of the release's AppImage (`/tmp/.mount_K2XPC-haKkeP`, "Transport endpoint is not connected") was left and taken down. 04:28: still awake.

## Ideas, none tried

- A window or a layer of the test app that gamescope goes on showing after its program is gone (the wrapper of 01:44 points that way).
- Steam waits for an app that it thinks is still there, so that neither its own page nor its timer for sleep comes back.

## Timeline

- 2027-01-01: opened. The user had to switch the Deck off by force.
