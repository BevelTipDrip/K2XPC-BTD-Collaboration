---
id: first-release
kind: issue
title: "A release of our own for people to test, Windows and Linux"
state: done
priority: high
opened: 2026-12-29
updated: 2027-01-02
cards:
  - "[[release-defaults]]"
issues:
  - "[[upstream-contributions]]"
  - "[[deck-pacing]]"
  - "[[input-latency]]"
docs:
  - setup-all-native.md
  - licence-statement.md
---
## Now (2027-01-02)

**0.3.0 is OUT since 11:08**, a full release, marked Latest (the user: "Yes, the text is fine, you can publish 0.3.0"): https://github.com/BevelTipDrip/K2XPC-BTD-Collaboration/releases/tag/btd-0.3.0. Branch `release/btd-0.3` and tag `btd-0.3.0` at 5c1535b, on [[sound-rays]]'s a008f08; zip, AppImage, checksums and
text in `<workspace>/captures/release/0.3.0`. [Data](../docs/data/release-0.3.0-2027-01-02.txt).
- **Measured on the Deck** the same morning, by turns: at the bridge 101, 96, 95 missed refreshes with 0.2.0, 23, 34, 65 with 0.3.0; the other scenes alike. The table is in the text.
- **The popping sounds are gone for the user's ears too** ("Confirmed, it is fixed."); `kb.py unconfirmed` was shown to them: the other eight are in 0.2.0 already.
- **The update from 0.2.0 tried** (off screen, in a copy): the launcher offers 0.3.0, downloads 73 MB in about a minute and installs it; settings, folder and the built game code stay. The files online have the checksums of those here.
- **Found while packing:** two names added to `kz/player.h` would have made everybody who updates build the game code again, which the text denies. Put back (5c1535b), and `tools/release_check.py` looks for it from now on.

## Before (2027-01-01)

**2027-01-01, 02:02: 0.2.0 is OUT**, as a full release, marked Latest (the user: "Yes, publish 0.2.0, but you can post it as a release instead of a pre-release"): https://github.com/BevelTipDrip/K2XPC-BTD-Collaboration/releases/tag/btd-0.2.0. Branch release/btd-0.2 and tag `btd-0.2.0` at 95ac46e, from setup/blood-2026-12-31; zip, AppImage, checksums and text also in `<workspace>/captures/release/0.2.0`. Suites without the game passed, both packages tried as they went out, measured against 0.1.1 in the same scenes: [data](../docs/data/release-0.2.0-2027-01-01.txt).
- The launcher of 0.1.1 found it, downloaded and installed it (off screen, in a copy): 2 of 326 files new, settings, folder and game code as before; a download that was broken off did no harm.
- The text, the README and the launcher still say "a version to test".
- Upstream is at 1.3.1 since 2027-01-01. **Compared the same night** in the same scenes on both machines: [data](../docs/data/upstream-1.3.1-2027-01-01.txt). The release's text has the table since then (the user: "Yes, update the release text with the comparison table"), with the delay, where upstream is quicker as delivered. FRAMES AHEAD 0 at VRR was as even as AUTO (2) in these scenes and 4 ms quicker. **Decided: AUTO stays** (the user, 2027-01-01: "Leave frames ahead as it is, people can choose to trade latency for better frame pacing if they choose. [...] the registered inputs are more consistent").
- The Deck still misses 213 of some 6,000 refreshes at the bridge at 90 Hz, and 25 in the fight.
- **For the next version** (2027-01-02), all on the fork, the last branch holds the others: [[physics-lock]], [[present-mode]], [[early-block-labels]], [[sounds-in-turns]] (off), [[reader-rests]], particles in every frame ([[particles-before]] and
  [[particles-half]] off), [[soldiers-apart]]: `feature/soldiers-apart` (c0caa59). As before each release: the user's own play; all suites, also spurs and services, which were not run for 0.2.0; the packages anew.

## Before (2026-12-31)

**2026-12-31, 02:31: 0.1.1 is OUT** (tag btd-0.1.1, 9d152f3; the user: "Yes, you can publish 0.1.1"). The packages started once each, the Deck's through the cut scene that crashed. The launcher of 0.1.0 found it, downloaded and installed it, and the settings stayed (tried off screen in a copy).

**2026-12-30, 20:49: OUT.** https://github.com/BevelTipDrip/K2XPC-BTD-Collaboration/releases/tag/btd-0.1.0, a pre-release, with `K2XPC-BTD-0.1.0.zip`, `K2XPC-BTD-x86_64.AppImage` and `SHA256SUMS.txt`. The user: "Let's push out the release, we can keep working on pacing/performance improvements, but this is way way better than the upstream." Branch `release/btd-0.1` and tag `btd-0.1.0` at 1afa300; Issues of the fork switched on (testers report there).
- Before it: suites passed (text, pad, mouse, renderer in nine variants, settings); both packages started once as they went out (rw-final on the PC, rl-final on the Deck through the canisters' explosion), no error; nothing private in the branch, the zip and the text.
- Measured for the text that day: FULLSCREEN against BORDERLESS ([data](../docs/data/display-mode-2026-12-30.txt)). Upstream is at 1.2.0; the table compares with 1.1.6 and says so.
- Next version: tag `btd-0.1.1`, the launcher looks for tags that begin with `btd-`.
- **Since 0.1.0, in the branch `release/btd-0.1` (491d8bc, on the fork since):** [[fewer-batches]], [[less-converting]] (four parts), [[menu-cap]], and the mended crash of [[particles-before]] (e76a28c), which 0.1.0 has. In the user's own versions on the PC and the Deck since 2026-12-30, 23:20 (the Deck's one before it: `K2XPC-BTD-x86_64.before-lighting`). For 0.1.1: the user's play test (desktop done 2026-12-31, [data](../docs/data/user-session-2026-12-31.txt); the Deck is next), both packages anew, all suites, one start each, the text, a go.

**2026-12-30, 21:20: ON HOLD.** The user: "Hold off on the release, because there's definitely something weird going on with the frame pacing architecture... Can you draw me a diagram of the frame start/present pipeline". Drawn from measured times: [frame-pipeline](../docs/data/frame-pipeline-2026-12-30.txt). Also decided by them:
- No tip to use 57 or 65 against flicker at 60 ("I wouldn't suggest 57/65"): taken out of README and release text (fac93e8; the packages of 15:08 still have it).
- No quicker way back after loading: "The input delay when loading in is fine. Frametime stability is more important, we can deal with input latency for a moment after loading."
- **AUTO on the Deck**: "Auto on the deck doesn't lock to 60, it's always 90(89.9xxx)". The menu's number is wrong: `display_hz` on Linux tells SDL's rate, which stays at 89.887 while the kernel's is 60.003 (`display_follow` uses that). Whether the frames themselves went at 90 in their session is open: its log was not read yet (the Deck slept).
- **Answered the same evening: the user was right, the frames too.** After four changes of the Deck's rate the screen is lost for good and AUTO goes by SDL's 89.887: [data](../docs/data/deck-screen-lost-2026-12-30.txt). The menu's number alone is corrected (3349dcb, local, on the user's Deck). The loss itself is mended too (9b6a9ce, the same evening) and tried with nine changes in play. New in the menu: INPUT WAIT (a2bbcfe; [input-wait](../changes/runtime/input-wait.md)). Local head b54631f; on the user's Deck; the play version on the PC as well. The packages have to be built anew before a release.

**The user:** "I'd like to build windows/Linux versions and post a release on our repo for people to test." Nothing is published without a go for the finished text and files.

## Before anything goes out

1. **Our switches have to be on by themselves.** They are off unless set, and players set none: a table of our defaults at the start of the program; KZ_X=0 still turns one off.
2. **The launcher looks for updates in upstream's releases** (`update_check`, launcher.cpp) and would put upstream's next version in the place of ours. To point at our releases, or off.
3. **The exe holds paths of the PC it was built on** (the pdb's place, `__FILE__`): built with the paths mapped away, and searched before it goes out.
4. The players' build ([[player-build]]): without recorders and switches that only measure.
5. A name and a version of its own in the launcher, the log and the window, so that a report tells whose build it is. README: what it is, credit to K2XPC and its author, what to report and where; nothing of the game in it.
6. Windows: `tools/package/make_package.sh`. Linux: `kb/tools/linux/deck/build.sh` puts our program into upstream's AppImage: look at what of it is upstream's.
7. Tried as a new player does: an empty folder, the launcher finds the game, builds the game code, a level; on this PC and on the Deck.
   `tools/release_check.py OLD.zip NEW.zip` (2027-01-02): what changes for somebody who updates, and whether the game code must be built again. The text has to say the same.
8. Release notes with what was measured, on what, and what is not tried (AMD and Intel cards on Windows, slower processors).

## Done (2026-12-29)

- Branch `release/btd-0.1` (local, db5b7cb) from feature/all-with-pieces: points 1 to 5, card [[release-defaults]]. The user on name and plan: "Yes that naming and plan are fine."
- 6: `K2XPC-BTD-0.1.0.zip` (73 MB) and `K2XPC-BTD-x86_64.AppImage` (98 MB), both searched for paths, in `<workspace>/captures/release/0.1.0`, with the programs' debug names (kept here, not for others) and the draft of the page. Steps: `make_package.sh build/rel build/package/K2XPC-BTD`; the Deck's `build.sh` with `REL=1`.
- 7 on this PC: done, the zip unpacked once more. On the Deck: an empty folder (`~/K2XPC-BTD-reltest`, `k2xdeck.py run NAME --program rel`), game code and 4,698 shaders built by the AppImage itself in 6 min 26 s, then the canisters' route and shooting, no error (rel-1, rel-2). The launcher's page on the Deck: seen in a picture (`gamescopectl screenshot FILE` with GAMESCOPE_WAYLAND_DISPLAY=gamescope-0), "Ready to play", started through the Steam shortcut. The user's own app there is this version now ("You can replace my version on the deck with the new one"); saves, settings and the old game code are in `~/K2XPC-BTD-backup-2026-12-29`, the old app beside it as `.previous`.
  A build started over SSH dies with the connection: `systemd-run --user`.
- **FRAMES AHEAD in the menu** (fe253ac, PC DISPLAY: AUTO, 0, 1, 2), asked for by the user before the release; seen in the game, changed while it ran. Suites on the branch (5f5061e): text, controllers, renderer in nine variants, all passed; the SPURS suite, which runs the game's code, not yet.
- **FRAME RESERVE and LEAD BEFORE REFRESH in the menu** (854ec61, [[present-thread]]): built for both systems, suites without the game passed (text, controllers, renderer in nine variants). To try in the game before the release: every step on the PC at UNCAPPED behind RTSS and at 120, with and without the canisters' explosion; on the Deck at 60 and 90 Hz.
  To play it on this PC: `k2xplay.py --release` (package play-release, with the recorder; no switches, the menu decides).
- **After the user's session of the 29th at night** ([[mouse-cut]], [[present-thread]]): a pace that holds behind RTSS (ebe808f), FRAME RATE: VRR (f00bb63). Both played by the user on the 30th: "everything felt pretty great to me". Packages built anew after it, from 34d3fea (2026-12-30, 01:20): text, pad, mouse and renderer suites passed, nothing private and nothing of the game in the zip; neither has been started yet. **Newer: e96a0ee** (02:42), with FRAME RATE: CUSTOM ([[custom-cap]]), the rates in order and AUTO on Linux; the suites passed, both packages started once and ran without an error. **Found on the way:** at the fixed 60 a frame stands in the line from the start of the level on, 16.7 ms of delay, and [[queue-drain]] tried every second and did not get rid of it; put right in 4f767e8, **both packages built again from cf80fdc** (2026-12-30, 15:08; with FRAME RESERVE AUTO at a quarter of a frame): all suites passed, nothing private in them, the AppImage started once on the Steam Deck at 60.0; the Windows package not started since ([data](../docs/data/custom-cap-2026-12-30.txt)). Not yet on the Deck: all since db5b7cb.
- **Open:** where testers report: the fork has Issues switched off. The tag is `btd-0.1.0`; the launcher looks for tags that begin so.

## Ruled out

## Evidence

- `strings` over package play-native: the user's folder in the pdb path and in five source paths.

## Timeline

- 2026-12-29: opened.
