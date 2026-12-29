#!/bin/sh
# make_package.sh [BUILD] [OUT]: lays out K2XPC as a player gets it, from a package build (default build/pkg, configured with
# -DK2XPC_PACKAGE=ON, made here when missing) into OUT (default build/package/K2XPC).
# No game data and no generated code goes in: the game module is built from the player's EBOOT on first launch.
# The toolchain comes from build/toolchain (tools/package/get_toolchain.sh): clang-cl and lld-link of the LLVM project's 19.1.5 release
# (the version of Visual Studio's, so that the game code compiles as in development). No scripts of any kind go in: some virus scanners take them for something bad (up to 1.1.7 Python was here).
cd "$(dirname "$0")/../.."; B=${1:-build/pkg}; O=${2:-build/package/K2XPC}
. ./env.sh; [ -f "$B/build.ninja" ] || cmake -S . -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl -DK2XPC_PACKAGE=ON -DKZ_PGO_RT=use > /dev/null || exit 1
ninja -C "$B" kz2 | grep -E "error|FAILED" && exit 1
TC=build/toolchain; [ -x "$TC/llvm/bin/clang-cl.exe" ] || { echo "build/toolchain is missing: run tools/package/get_toolchain.sh"; exit 1; }
rm -rf "$O"; mkdir -p "$O/sdk/include/kz" "$O/sdk/game" "$O/sdk/lib" "$O/sdk/shaders" "$O/tools" "$O/toolchain/llvm/bin" "$O/toolchain/llvm/lib/clang" "$O/game"
cp "$B/K2XPC.exe" "$O/"
D="$O/UPDATE AND GAME DATA HERE"; mkdir -p "$D"   # where the player puts the game; the launcher writes the same note when it is missing (kDataFolderNote in launcher.cpp)
sed 's/$/\r/' > "$D/READ ME - WHAT GOES HERE.txt" <<'EOT'
Put your own copy of Killzone 2 in this folder, in folders of any name:

  1. The game: the disc copied to your PC, the folder that holds PS3_GAME (BCES00081 from Europe, BCUS98116 from the USA or BCAS20066 from Asia).
     A decrypted .iso of the disc works too. Leave it as it is, K2XPC reads the game from it.
  2. Update 1.29, extracted (a folder with PARAM.SFO and USRDIR), with its EBOOT decrypted and saved as USRDIR\EBOOT.elf.
     K2XPC does not decrypt anything.
  3. Update 1.28's data, extracted (a folder with PARAM.SFO and USRDIR holding added_data_ps3.psarc and patch_data_ps3).
     If 1.28 and 1.29 are already in one folder, as a PS3 leaves them, that one folder is enough.

For example:
  UPDATE AND GAME DATA HERE\Killzone 2\PS3_GAME
  UPDATE AND GAME DATA HERE\Update 1.29\USRDIR\EBOOT.elf
  UPDATE AND GAME DATA HERE\Update 1.28\USRDIR\added_data_ps3.psarc

Optional: the map packs (DLC), dlc_1_data_ps3.psarc, dlc_2_data_ps3.psarc and dlc_3_data_ps3.psarc, decrypted, in any folder in here.
They are the same for every region. Everything else works without them. Their maps appear in Skirmish's map list.

Then press SCAN AGAIN in K2XPC (or start it again). K2XPC only reads these files: it never changes them.
EOT
cp "$B/K2XPC.lib" "$O/sdk/lib/"
cp runtime/include/kz/*.h "$O/sdk/include/kz/"
cp runtime/game/game_module.cpp runtime/game/fltused.cpp runtime/game/k2xpc_game.def "$O/sdk/game/"; cp tools/pgo/spu_windows.profdata "$O/sdk/game/spu.profdata"
cp build/tools/ppurecomp.exe tools/ppurecomp/hooks.txt "$O/tools/"
cp runtime/game/shaders/pipelines.k2x "$O/sdk/shaders/"     # render states and program hashes: tools/shaders/pipeline_list.py
cp -r "$TC/llvm/." "$O/toolchain/llvm/"
cat > "$O/THIRD_PARTY.txt" <<'EOT'
K2XPC includes this program of others, unchanged, to build the game on this PC from your own copy:

LLVM 19.1.5 (clang-cl, lld-link and clang's headers), toolchain/llvm
  https://github.com/llvm/llvm-project/releases/tag/llvmorg-19.1.5
  Apache License 2.0 with LLVM Exceptions: toolchain/llvm/LICENSE.TXT

Online play, inside K2XPC.exe, from K2XPC-MP by Palamartchuk
  https://github.com/Palamartchuk/K2XPC-MP
  MIT License: at the end of this file

Opus 1.5.2, inside K2XPC.exe, for voice chat
  https://opus-codec.org
  BSD license: at the end of this file

K2XPC contains nothing of the game: no data, no code. You need your own copy.
EOT
{ printf '\nOnline play\n\n'; cat online/LICENSE.txt; printf '\nOpus\n\n'; tr -d '\r' < "$B/_deps/opus-src/COPYING"; } >> "$O/THIRD_PARTY.txt"
tr -d '\r' < "online/HOW TO PLAY ONLINE.txt" | sed 's/$/\r/' > "$O/HOW TO PLAY ONLINE.txt"
cat > "$O/README.txt" <<'EOT'
K2XPC - Killzone 2 on PC, from your own copy

K2XPC contains nothing of the game. It needs your own Killzone 2, put in the folder UPDATE AND GAME DATA HERE (in folders of any name):
  - the European disc, BCES00081, the USA disc, BCUS98116, or the Asian disc, BCAS20066, copied to your PC (the folder holding
    PS3_GAME). The USA and Asian versions are the same game, but they have been tested less than the European one.
    A decrypted .iso of the disc works too, just as it is.
  - update 1.29 for it, extracted, with its EBOOT decrypted and saved as USRDIR/EBOOT.elf. K2XPC does not decrypt anything.
  - update 1.28's data, extracted: USRDIR/added_data_ps3.psarc and USRDIR/patch_data_ps3. The 1.29 update holds only the new EBOOT.
  - optional: the map packs (DLC), dlc_1_data_ps3.psarc to dlc_3_data_ps3.psarc, decrypted. Any region's. Their maps appear in Skirmish.
    Both updates in one folder (as a PS3 leaves them) works, and so do the two in folders of their own: K2XPC puts them together in
    its userdata folder without changing yours. READ ME - WHAT GOES HERE.txt in that folder shows an example.

You need: Windows 10 or 11 (64-bit), a graphics card with Vulkan, a processor with AVX2 (2013 or newer), about 300 MB free.
Put this folder somewhere you can write to (not Program Files).

1. Put the game and both updates in UPDATE AND GAME DATA HERE, or keep them where they are and pick their folder with CHOOSE FOLDER.
2. Start K2XPC.exe. It looks through that folder and shows what it found and what is missing (OPEN DATA FOLDER opens it,
   CHOOSE FOLDER picks another one, SCAN AGAIN looks again).
3. The first start builds the game code and prepares the shaders on your PC. THREADS sets how many of your processor's threads
   it uses: AUTO suits most PCs, fewer leaves room for other programs. About a minute with 16 threads, two with 4; longer on
   older processors. Each thread can need 1.5 GB of memory, so choose fewer if the PC runs short.
4. PLAY.

ONLINE is for WARZONE and off by default. It needs a server that somebody runs: a public one from the list on that page, or one you got a link for.
HOW TO PLAY ONLINE.txt says how, step by step.

DESKTOP SHORTCUT in the launcher puts a shortcut on your desktop that starts the game straight away, without the launcher. If
something is missing it opens the launcher instead. In Steam, add K2XPC.exe and write  --play  in its launch options for the same.
K2XPC up to 1.1.6 had K2XPC Skip Launcher.exe for this. An old one still works; you can delete it.

Updates: when it opens, the launcher asks GitHub whether there is a newer K2XPC. If there is, UPDATE TO ... appears at the top: press it and
K2XPC downloads it, installs it, starts again and shows "what changed.txt". Your saves, settings and game files stay as they are. To switch
the question off, add the line  update_check 0  to k2xpc.cfg. CHECK FOR UPDATES at the top asks at any time.

LANGUAGE is in the main menu under PC SETTINGS: 16 languages; French, Italian, German, Spanish, Polish and Russian also have voices.
Settings are in the game: PC SETTINGS in the main menu, and PC DISPLAY, GRAPHICS, MOUSE AND KEYBOARD, CONTROLLER and MODIFIERS under
OPTIONS in the pause menu. Saves and the logs are in the userdata folder (SAVES in the launcher opens it):
k2xpc.log is the latest run, k2xpc.1.log to k2xpc.4.log the four before it.
Something looks wrong (colours, flicker, missing things)? Press F9 while you see it. The game stands still for a few seconds and writes a
picture and a recording to userdata/bug_reports. Send that folder and the k2xpc logs in userdata to whoever gave you K2XPC.
In the game: keyboard and mouse, Xbox, DualShock 4, DualSense (PS5) and PS3 controllers. In the launcher: keyboard, mouse and Xbox controllers.
PS3 controller: plug it in with its USB cable (no Bluetooth) and press SET UP PS3 CONTROLLER at the top of the launcher, once for each USB
port. It then uses WinUSB, a driver that is part of Windows, and other programs cannot use it. To undo it: Device Manager, uninstall
"PLAYSTATION(R)3 Controller", plug it in again.
EOT
find "$O" -type f | grep -iE "\.(py|pyc|pyd|ps1|bat|cmd|vbs|js|sh)$|python" && { echo "scripts in the package"; exit 1; }
du -sh "$O" | cut -f1
