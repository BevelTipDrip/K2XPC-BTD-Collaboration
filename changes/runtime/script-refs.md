---
id: script-refs
title: "KZ_SCRIPT_REFS: script objects that name a deleted game object are found in a table, not by a search"
digest: "Noting a new userdata must cost next to nothing: hash lists by pointer made the scripts 2 ms a tick slower. Never build the table by a search (0.6 ms)."
chapter: often
plain: "Each time an object disappeared, the game went through all objects of its script engine to clear the references to it. Now a small table leads straight to them."
gain: "A tick in which something is deleted: 4.3 to 3.6 ms on average; one search 576 us, the table 4 us. Nothing in ticks without a deletion"
area: runtime
status: active
default: on
origin: ours
upstream: accepted 1.1.3
files:
  - runtime/src/ppu_native.cpp
  - runtime/src/replace.cpp
symbols:
  - refs::gone
  - refs::made
  - refs::note
settings:
  - KZ_SCRIPT_REFS
tests: []
docs:
  - data/machine-gun-2026-12-27.txt
issues:
  - giant-ticks
depends_on: []
related:
  - newest-count
  - tick-spread
checked: 2026-12-27
---
## What it does

The game's scripts run on Lua 5.1.1. A script holds a game object as a userdata of 8 bytes: a pointer and the word C0FFEE. When an object is deleted, `sub_55A380` calls `sub_3F20A8(lua_State, old, new)`, which goes through the
list of all userdata (from the first thread on: `global_State` + 100) and puts `new`, mostly 0, into those that name `old`. In a level that is 13,000 of them and 0.6 ms on average, for each object.

Now each userdata is noted where all are made (`sub_3FF290`): a table with one line for every place in memory that has been one, the pointers side by side, and a small hash from the place to its line. A deletion compares the whole
table (57,000 pointers, 3.9 us), looks at each hit in the game's memory (type, length, marker, pointer) and changes it.

Both functions are replaced when the game module is loaded ([[native-functions]]), so the game code need not be built anew. `sub_3F20A8` is so small that it begins with reading a register from the context; `replace.cpp` takes that now.
0: the engine's search. 2: both, compared, with counts in the log. 3: by turns of two seconds (`tools/k2xturns.py`).

## Invariants

- Every such userdata passes `sub_3FF290` (its only caller is lua_newuserdata, `sub_3FF438`). The pointer is written by the caller afterwards, so a new one is noted when the next is made or something is deleted.
- The collector frees them without telling. A line stays until its place is used again; what is found is looked at first. Freed memory that still holds all four values may get the new pointer too: nobody reads it.
- Nobody uses what `sub_3F20A8` returns (all three ways to it looked at).

## Interactions

- [[newest-count]]: a tick that takes long makes the main thread ask late for the pixel counts; both together keep a long tick from being paid twice.
- On plain 1.1.2 neither shows: frames take 7 ms there for other reasons, which pull request 133 removes. On top of 133, in turns, both together: 0.1 % low 135 to 184 and 125 to 164 fps.

## Evidence

[Data](../../docs/data/machine-gun-2026-12-27.txt). Both compared on a whole route: 128 deletions, 1,306 references, none missed. In turns, two runs: ticks in which something goes 4.30 ms on average with the search (45), 3.60 with the table (64);
the longest frame there 5.2 to 4.5 ms in the middle, 7.8 to 6.5 for one in ten. The 1 % and 0.1 % lows of 50 s of steady fire do not show it: only about one tick in twenty deletes something.

## History and pitfalls

- 2026-12-27, first form: the index was made by one search, again and again as it grew. One search costs what it was to save: no gain in turns.
- Second form: hash maps in both directions. Right, but thousands of userdata name the same object (the player), and taking one out of such a list made every new userdata slow: the scripts took 2 ms a tick more, in both turns.
