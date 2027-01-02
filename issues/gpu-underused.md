---
id: gpu-underused
kind: issue
title: "The card is busy but under-used: 98 % usage at as little as 350 W"
state: open
priority: high
opened: 2026-12-30
updated: 2027-01-02
cards:
  - "[[fewer-batches]]"
  - "[[less-converting]]"
issues:
  - "[[gpu-starved]]"
  - "[[graphics-beyond-the-console]]"
docs:
  - data/gpu-trace-2026-12-30.txt
  - data/gpu-depth-picture-2026-12-30.txt
  - data/gpu-light-picture-2026-12-30.txt
---
## Now (2027-01-02): two of three places done; what leaves the scene pass empty is open

- Done on 2026-12-30: [[fewer-batches]] (11 % less time for the card) and [[less-converting]]. The heavy view uncapped: 257 frames a second at 393 W before, 306 at 405 to 417 W after. The depth picture for hiding things stays as it is.
- **Open:** the scene pass (0.58 ms) is only 27 % full with no unit near its limit; the conversion of the lights' alpha is left ([data](../docs/data/gpu-light-picture-2026-12-30.txt)). Nothing is running here.

## Before (2026-12-30)

**Looked into with Nsight the same evening, as the user asked** ("The real solution is to use profiling software to look at what the GPU does in a given frame"): [data](../docs/data/gpu-trace-2026-12-30.txt). The front end waits for a drain 74 % of the frame, 163 drains; the shader units are empty 38 % of it and at 30 % of their instructions. Three places to go for, none built:
1. **The drains between the steps**: done, [[fewer-batches]] (feature/fewer-batches, 2026-12-30): 11 % less time for the card. Not the number of drains was it but the cuts every 100 draws.
2. **Conversions that could go**: done, [[less-converting]] (feature/less-converting, 2026-12-30): another 0.27 ms. In the heavy view, uncapped, 257 a second before both changes and 306 after. The light picture (C1E30000): three of its four built on feature/grading-four the same night, the card 79 to 71 % busy at VRR 237 ([data](../docs/data/gpu-light-picture-2026-12-30.txt)); the lights' alpha is left. Where it was:
   **The conversions of the AA picture** (0.68 ms, with the other conversions 1.03, 28 % of the card's work): read the samples where they are needed instead of a whole picture turned over first.
3. **Our own depth picture for hiding things** (0.20 ms): looked into the same evening, stays as it is ([data](../docs/data/gpu-depth-picture-2026-12-30.txt), [[hzb]]): with a quarter of the reads only 2 frames a second more, and it could hide what can be seen.
The scene pass (0.58 ms) is only 27 % full with no unit near its limit: why is open.

**Noted only, nothing to do yet.** The user, 2026-12-30: "with the new shadow/quality changes in the last update, GPU load has increased. I believe this is to be expected, and I do have shadows turned up a bit (You also mentioned MSAA being 4x, but my desktop has always used 4x). That being said, we have a lot of GPU usage that's not "real". at 98% usage, the GPU reads as little as 350W, so it's busy, but under-utilized. Don't take any action now, but note it in the work queue."

The user's settings on the desktop: 3840x2160, MSAA 4 (always), shadow distance 200, detail 250 %. The card: an RTX 4090, 450 W.

## Known

- Session of 2026-12-30 (`data/mouse-window-2026-12-29.txt`, VRR 237): the card took 3.1 to 4.2 ms a frame, of the 4.22 that 237 a second leave. The log of the same session: 1,700 to 4,100 draws, 43 to 100 passes and 18 to 43 batches a frame.
- 98 % usage says that something was running all the time, not how much of the card it filled. Which part of a frame leaves it empty is not measured. [[gpu-starved]] was about a card that stood idle; this is another matter.

## To do, when it is its turn

1. Watts, clock and usage with the shadow settings of before and now, at one spot, so that the share of the new shadows is known.
2. Which passes leave the card empty: Nsight Graphics GPU Trace at that spot (skill gpu-profiling), unit by unit. Only then what to change.

## Timeline

- 2026-12-30: opened.
- 2026-12-30: fewer batches and less converting built and in the start version; the depth picture tried and left. The heavy view uncapped: 257 a second at 393 W before, 306 at 405 to 417 W now.
