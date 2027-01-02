# The setup of 2026-12-29: everything of ours, with the SPU programs written anew

**Superseded (2027-01-02):** the current version, its branch and how to start it are in [START-HERE](START-HERE.md), "Current state". What follows is the state of 2026-12-29 and stays as a record;
`k2xplay.py --native` still starts that old package.

The user: "We have everything performing really well, so make sure this setup exists on a branch."

| | |
|---|---|
| Branch | **`setup/all-native-2026-12-29`** (e00b992; on the fork since 2026-12-29, the user: "Yes, you can push it to GitHub."). On `work` (upstream 1.1.2 and our changes), with the ten native programs, the native ray casts, collision tree and physics, the pacing of the Deck, and `KZ_MEMORY_AHEAD` |
| On the Deck | `~/Applications/K2XPC-BTD-test-x86_64.AppImage`, built from it; started by hand it switches on what `tools/linux/deck/AppRun-test` lists, over `switches.txt` |
| On the PC | package `play-native`; `py -3.14 kb/tools/k2xplay.py --native` starts it with the player's own saves and settings and all switches (`ALL` and `NATIVE` in k2xplay.py) |
| Game code | that of `feature/native-jobs`: nothing in it changed since |

What it brought on the Deck, the same explosion at 60 (canisters, one player's route): 50 and 54 missed refreshes this morning, 1 in all in the four runs after the last rewrite. [Data](data/deck-pacing-2026-12-28.txt).

**Since the evening of 2026-12-29: branch `setup/all-native` (4ad0bea; on the fork since 2026-12-29, with the user's go) goes on from it with visibility as a whole ([visibility-native](../changes/spurs/visibility-native.md)).** The Deck and the PC package have that one; the exe of e00b992 lies beside it as `K2XPC-e00b992.exe`. Not checked by ear: how walls muffle sounds ([kdtree-native](../changes/spurs/kdtree-native.md)).

Every switch is off unless set, so the branch without switches behaves as `work` does. It holds test code, too (recorders, tapes, routes, `KZ_REFLEX`): for a pull request each change is taken out by itself.
