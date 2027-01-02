# Saves and routes for test runs: what is known good

**Look here before a run, not at the file names** (the user, 2026-12-31, watching a run with their own long recording: "Do you not have the known good saves+scripts recorded down?"). They lie in `<captures>/saves` and `<captures>/routes`, on
this PC only (they hold data of the game). `tools/k2xauto.py` knows the same list (`ROUTES`) and refuses a route that is not on it, or one with another save than its own.

## Routes: played by the user, played again by the script

| What it is for | Save | View | How long | Notes |
|---|---|---|---|---|
| **An explosion**: the canisters in the guard tower | `route-canisters` | `route/blast` | about 36 s, then the view is held | trimmed from the user's recording. Read it with `tools/k2xblast.py` (it finds the explosion by its rays). With a recorder: `KZ_WAITS_LAST=150` (megabytes, not seconds: 11 s at 237 fps, some 20 on the Deck, with jobs) or more, else the start fills it. God mode on. On the Deck: `--views route` |
| **The bridge** (balcony): the drawing thread, frame spikes | `route-balcony` | `route/balcony` | some 2 min, then the view is held for `--seconds` | God mode on. 48 s of the held view for a judgement, 12 s are too few. **Also on the Deck** (the user, 2026-12-31): `k2xdeck.py run NAME --save route-balcony --route balcony --views route,still`; there the way itself is the test, the card is full on it |
| **The mounted gun and the burning building**: a battle | `route-spikes` | `route/spikes` | some 75 s, then the view is held | the fight goes differently each time |
| **A heavy fight with effects and sound** (Blood Meridian) | `route-blood-fight` | `route/blood-fight` | 45 s, then the view is held | the street at the mission's start; the first 45 of the user's 130 s (2026-12-31, 23:27), as the work is heaviest there: 6.4 to 7.8 ms of SPU work a frame on the PC at 60, 5.2 to 7.3 after it. God mode on; both scripts skip the scene before it. Replayed within 0.9 m of the recorded way. On the desktop all of it at the cap; the user's dips were on the Deck |

**`k2xauto.py` measures only the seconds after a route.** For the route itself: `tools/k2xroutelows.py RUN` (PC, needs `KZ_PACE_LOG`), `tools/linux/deck/read/shown.py` and `misswhen.py` (Deck).

**Levels, for anything others read** (the user: "Just use the level names"): `route-canisters`, `route-balcony`, `route-spikes` and `heavy-level2` are in **Corinth River** (the first mission; "second level" in older notes is wrong), `route-blood-fight`, `blood-meridian` and `blood-user` in **Blood Meridian** (the second).

**Never block the Deck's sleep** (`systemd-inhibit`): Steam, refused once, stays half asleep with a black screen and has to be switched off ([deck-black-after-tests](../issues/deck-black-after-tests.md)). Nor ask for its sleep timer to be off (the user, 2027-01-01: "I don't want it to end up with the deck left on. Just message me when you want it woken up, and have your tool automatically detect when the deck is awake"): tell the user, and start with `k2xdeck.py run .. --wait 7200`. Runs there only with the user's word for that series.

**Not for tests:** `canisters.raw`, `canisters.route` (the user's whole recording: more than three times as long as `blast`), `balcony.raw`, `spikes.raw`, `spikes-asplayed.txt`, `blood-fight-full.txt` (recordings as they came), `aim`, `walk`, `selftest` (steps on the way to the others).

## Saves with fixed views

| Save | Views | What it is for |
|---|---|---|
| **`heavy-level2`** | `smoky` (standing), `swing`, `fire`, `light` | the start of the second level: the usual place. Repeats within 1 to 3 fps; also on the Deck |
| `corinth-sands` | `smoky`, `light` | the first level, the beach |
| **`blood-meridian`** | PC: `smoky` (standing), `swing`, `fire`; Deck: `still`, `swing`, `fire` | the start of the second mission, in the street; the scene before it is skipped by both scripts. The only place with volumes that hide what is in them, and with particles and a reverb that are handed back ([data](data/blood-meridian-2026-12-31.txt)). Made with `K2X_MISSION=1/0` (MISSION SELECT, `KZ_TEST_UNLOCK=1`) |
| `deck-battle` | by hand | the checkpoint before the tank battle, not the battle itself |

The others in the folder (`barrels`, `before-the-drop`, `desk-battle`, `deck-cutscene`, `before-transfer-20261227`) were kept once for one question: nothing is written down about them as a test.
