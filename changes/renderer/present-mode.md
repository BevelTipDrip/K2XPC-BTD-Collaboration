---
id: present-mode
title: "PRESENT MODE: the player chooses between MAILBOX and FIFO"
digest: "No effect on the Deck while its own frame limit is on: gamescope makes every swapchain FIFO then. Switch the limit off to compare. AUTO is as before."
chapter: renderer
plain: "A finished picture can replace one that is still waiting for the screen (MAILBOX), or each waits for a refresh of its own (FIFO). The first is younger, the second never throws a picture away. The player can now try both."
gain: "not measured on the Deck; on the PC at 120 FIFO lets G-Sync follow: 21.3 ms from hand to screen against 23.6, as even as before"
area: renderer
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/gpu/vk.cpp
  - runtime/src/port_settings.cpp
  - runtime/src/port_settings.h
  - runtime/src/port_text.cpp
symbols:
  - way_wanted
  - GFX_PRESENT
settings:
  - KZ_PRESENT_MODE
tests:
  - tests/settings/run.sh
docs:
  - data/present-mode-2027-01-01.txt
issues:
  - "[[deck-pacing]]"
depends_on: []
related:
  - "[[present-thread]]"
  - "[[screen-rate]]"
checked: 2027-01-01
---
## What it does

A row PRESENT MODE in PC DISPLAY, below FRAME RESERVE: AUTO, MAILBOX, FIFO. AUTO is what the port did before, and the menu says what that is right now: IMMEDIATE at UNCAPPED and VRR, MAILBOX at every other FRAME RATE. A change makes the swapchain anew at the next picture. `KZ_PRESENT_MODE` (mailbox, fifo, immediate) wins over the menu.

Asked for by the user (2027-01-01): "let's add the option to change between Mailbox and FIFO in the options menu, at least so it can be tested for the time being."

## Invariants

- AUTO changes nothing for a player who never opens the row.
- The mode is read in one place (`way_wanted`), and the swapchain remembers what it was made for (`swap_way`).

## Interactions

- **The Steam Deck's own frame limit**: while it is on, gamescope's layer asks for FIFO whatever the game wants (read in its source, [data](../../docs/data/deck-pacing-2026-12-28.txt)). So earlier "MAILBOX against FIFO" runs there compared FIFO with itself.
- G-Sync follows the pictures with FIFO and IMMEDIATE, not with MAILBOX. A fixed FRAME RATE with FIFO therefore runs on the timer, not on the monitor's refreshes.
- Every switch costs 4 to 5 s of longer delay while the presenting thread works its cushion off: compare after that.

## Evidence

- [Data](../../docs/data/present-mode-2027-01-01.txt): the three modes in turn in one run at 120 and one at VRR, FIFO from the start, the row stepped through in the game's own pause menu.
- Settings suite (84 checks), text suite (255,230 cases), renderer scenes (762 checks): nothing wrong.
- The Deck: built (players' build, 0.2.0 by name), not run there yet.

## History and pitfalls

- 2027-01-01: made (09a71e9, feature/present-mode, local). It holds [[physics-lock]] too.
- A mending of Windows' verdict about a variable refresh was tried beside it (feature/look-anew, 062ef57) and not taken in: following again brought no shorter delay, and the switch to FIFO became rougher.
- Windows' screenshots stand still after a live switch to FIFO in fullscreen; the picture on the monitor does not.
