---
id: card-starts-late
kind: issue
title: "Now and then the card begins a frame 1 to 3 ms after it was sent: what does it wait for?"
state: open
priority: medium
opened: 2026-12-30
updated: 2026-12-30
cards:
  - "[[wait-audit]]"
  - "[[present-thread]]"
issues:
  - "[[gpu-underused]]"
  - "[[gpu-starved]]"
docs:
  - data/fixed-refresh-60-2026-12-30.txt
---
## Now (2026-12-30)

**Noted, not begun.** The user, 2026-12-30: "add looking into the late start on the card to the work queue, there could legitimately be something making the card wait before it starts it's work."

Found through one spike on the frame time graph (session sixty-20261230-132919, fixed 60 on a fixed 59.997 Hz screen, MSAA 4): one picture was handed over after 18.15 ms, the next after 15.19. The game and the queue were in time. The frame's first batch began on the card 2.87 ms after `vkQueueSubmit`; usual is 0.32, at most 0.40 in the 120 pictures around it. Then the card worked as long as always (6.3 ms, usual 6.1).

## Known

How long the card takes to begin after a rest of 1.5 ms or more (`tools/k2xcardstart.py`; menus and loading are in it):

| Recording | Starts | Middle | 99 of 100 below | Longest | Over 1 ms | Over 2 ms |
|---|---|---|---|---|---|---|
| that session, F8 (the last minute) | 3,978 | 0.32 ms | 1.11 | 18.2 | 113 | 4 |
| that session, all of it | 6,678 | 0.32 | 1.58 | 18.2 | 434 | 57 |
| fx-60, 4 minutes by script (MSAA 2) | 14,770 | 0.34 | 0.86 | 16.3 | 34 | 15 |
| gs-60, the same with G-Sync at 240 Hz | 14,742 | 0.34 | 0.63 | 10.9 | 42 | 25 |

So it is rare, but not a single case. On a fixed screen at 60 nothing shows, since the pictures stand some 11 ms in front of the refresh; with G-Sync, and near the limit of the card, it would.

## What it could be

1. **Something of ours.** On the main queue only a frame's last batch waits for a semaphore (`sem_acquire`: that the compositor has let go of the image). A batch behind one that waits begins no sooner, so a frame could be held by the end of the one before. In the spike above that one was done 10 ms before, so not there. Pictures are presented on a second queue of the same family: does the card have to switch between them?
2. **Another program**: the desktop window manager puts the screen together in borderless, a browser, the recorder of the driver.
3. **The card asleep**: at 60 it works 6 of 16.7 ms, and its clocks go down between frames.
4. **The driver or Windows** hands the work on late (hardware scheduling).

## To do, when it is its turn

1. Which of the four: `capture-session.ps1 -Gpu` (WPR JitterGpu) with `tools/etw/etw_gpu_packets.py` at the fixed 60, beside our recorder: who has the card at that moment. The user starts it (administrator).
2. If nobody has it: the same with the driver's power management at its highest, one run, to tell 3 from 4.
3. If it is ours: which semaphore, by the batch.
4. How often at 237 with G-Sync, where the card hardly rests.

## Timeline

- 2026-12-30: opened, counted in the recordings that were there.
