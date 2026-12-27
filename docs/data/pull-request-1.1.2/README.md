# The numbers behind the pull request to K2XPC 1.1.2

![Frame times of both versions](frame-times.png)

**The files here:** the time from one frame to the next in milliseconds, one frame a line, nothing left out. `level2` is the start of the second level, `corinth` the checkpoint of Corinth Sands. Standing: the
view that the save begins with. Swinging: the view goes 70 degrees to each side and back in 8 seconds. Shooting: 40 degrees, and 2.5 of 3 seconds of fire. Away: turned round by 180 degrees. `6cores`: the same processor kept to six of its eight cores (`KZ_AFFINITY=FFF`).

**The tables:** `python k2xlows.py *.txt` ([script](../../../tools/k2xlows.py), plain Python).

| | frames | average | 1 % low | 0.1 % low | longest, ms | frame to frame, 99 of 100 under, ms |
|---|---|---|---|---|---|---|
| corinth-away-8cores-1.1.2 | 2547 | 182 | 145 | 136 | 7.6 | 1.68 |
| corinth-away-8cores-pull-request | 3317 | 237 | 221 | 203 | 5.2 | 0.61 |
| corinth-shooting-8cores-1.1.2 | 2437 | 174 | 125 | 118 | 8.8 | 1.93 |
| corinth-shooting-8cores-pull-request | 3317 | 237 | 209 | 182 | 5.7 | 1.23 |
| corinth-standing-8cores-1.1.2 | 1679 | 120 | 98 | 94 | 10.8 | 2.31 |
| corinth-standing-8cores-pull-request | 3318 | 237 | 221 | 204 | 5.2 | 0.61 |
| level2-shooting-6cores-1.1.2 | 1942 | 139 | 82 | 74 | 14.1 | 4.07 |
| level2-shooting-6cores-pull-request | 3082 | 220 | 150 | 138 | 7.7 | 2.92 |
| level2-shooting-8cores-1.1.2 | 1726 | 123 | 81 | 72 | 14.4 | 2.84 |
| level2-shooting-8cores-pull-request | 3317 | 236 | 180 | 128 | 8.2 | 2.22 |
| level2-standing-6cores-1.1.2 | 1628 | 116 | 91 | 85 | 11.8 | 4.36 |
| level2-standing-6cores-pull-request | 3244 | 232 | 147 | 135 | 7.5 | 3.65 |
| level2-standing-8cores-1.1.2 | 1597 | 114 | 93 | 88 | 11.5 | 2.35 |
| level2-standing-8cores-pull-request | 3317 | 237 | 210 | 197 | 6.7 | 1.10 |
| level2-swinging-6cores-1.1.2 | 2394 | 171 | 88 | 78 | 14.5 | 3.49 |
| level2-swinging-6cores-pull-request | 3216 | 230 | 160 | 149 | 7.7 | 2.67 |
| level2-swinging-8cores-1.1.2 | 2381 | 170 | 90 | 83 | 12.4 | 2.04 |
| level2-swinging-8cores-pull-request | 3318 | 237 | 208 | 165 | 7.7 | 1.24 |

**The PC:** Ryzen 7 7800X3D, 64 GB DDR5-6000, RTX 4090 (driver 616.92), Windows 11. 3840x2160, MSAA 2, post effects 1440, shadow maps 4096, LEVEL OF DETAIL 250 %, field of view 90, borderless, UNCAPPED, with RTSS holding the program to 237 fps: averages end there.
No switch set in either version, so `KZ_FRAMES_AHEAD=2` is off. One run each, 14 seconds a view, 27 December 2026.

**How to do it again:** `KZ_FRAMES=<file>` writes the time of every flip (upstream's own). The same place, view and keys each time: `tools/k2xauto.py` here, which steers the game through `KZ_KBM_LIVE` as upstream's `tools/bench/sands.py` does.

## Numbers in the pull request that come from other builds

| What | Build | Where |
|---|---|---|
| Each change taken out by itself (1 % lows) | our whole work on 1.1.0, 26 December | [one-by-one](../one-by-one-2026-12-26.txt) |
| The steps one after the other | the series on 1.1.0, 24 and 25 December | [second half](../series-15-2026-12-25.txt), [first half](../series-1.1.0-2026-12-24.txt) |
| Our native functions against those of 1.1.1 | our work on 1.1.1, 27 December | [work on 1.1.1](../work-on-1.1.1-2026-12-27.txt) |
| How near the native functions are to the originals | the same work, 26 December | [physics](../physics-native-2026-12-26.txt), [rays](../native-physics-and-player-build-2026-12-26.txt) |

They have the changes in common with the pull request, not all of the code: ours also holds a recorder and experiments.
