---
id: f9-recorder
title: "The F9 recorder takes the registers from the renderer when a recording starts, instead of following every command"
digest: "The launcher always sets KZ_BUGS, so what it costs every player pays: 0.76 ms a frame before this. Measure with KZ_BUGS set, as k2xauto.py now does."
chapter: port
plain: "The recorder for bug reports followed every graphics command, for every player, in case somebody presses F9. Now it copies the state when a recording starts."
gain: "0.76 ms a frame"
area: renderer
status: active
default: on
origin: ours
upstream: submitted https://github.com/dodoflump/K2XPC/pull/133
files:
  - runtime/src/rsx_main.cpp
  - runtime/src/rsx_backend.h
  - runtime/src/gpu/state.cpp
symbols:
  - shadow_method
  - cap_start
  - rsx_set
  - rsx_constants
  - backend_state
settings: []
tests:
  - tests/rsx
docs:
  - data/f9-recorder-2026-12-24.txt
issues:
  - "[[drawing-thread]]"
depends_on: []
related:
  - "[[queue-stages]]"
checked: 2026-12-24
---
## What it does

F9 writes a picture and a recording of two frames. A recording begins with the value of every register, so upstream kept a copy of each command's value as it went by (`shadow_method`), whenever `KZ_BUGS` is set, and the launcher sets
it for every player. 270,000 values a frame at the heavy place. The renderer has the same values in its own registers: `cap_start` now asks for them (`backend_state`). Only the registers from 2000 on (copies, user commands; few) are
still followed.

## Invariants

- `cap_start` runs on the renderer's thread, between commands (`rsx_flip`, or before the first): then `reg` holds what all commands so far have set.
- A renderer without `state` (rsx_null) is followed as before.
- With the two threads of [[queue-stages]], `rsx_set` and `rsx_constants` go through `rsx_method` while a recording runs, so that each value is written to the file.
- Registers that the game never sends are now in the file too, with the renderer's starting value: 12 are not 0, and rsxreplay starts with the same.

## Interactions

- [[queue-stages]]: refused to start while `KZ_BUGS` was set, that is for every player who starts the game in the usual way. Now only `KZ_CAPTURE` keeps it from starting.
- Frame times taken before 2026-12-24 16:22 with k2xauto.py, those of the series among them, were without `KZ_BUGS`: a player's were longer.

## Evidence

[Data](../../docs/data/f9-recorder-2026-12-24.txt). Heavy place, standing still, series with [[small-textures]]:

| | average | 1 % / 0.1 % low |
|---|---|---|
| without KZ_BUGS | 160 fps | 135 / 129 |
| with it, before | 143 | 121 / 114 |
| with it, this change | 158 | 128 / 122 |

Plain 1.1.0, where other things set the pace: 121 without, 119 with.

- A build that did both compared them at three recordings: 0 of the registers the game had sent differ, 0 words of program, 0 of constants, the same positions; 12 never sent.
- Replays: the second frame comes close to the game's picture (1.6 % of the pixels off) or lacks part of the lights (25 or 47 %), with the old way as with the new. It depends on the frame.

## History and pitfalls

- 2026-12-24: found because the test script began to set KZ_BUGS, to test [[queue-stages]] as a player has it, and every run was 0.8 ms longer.
