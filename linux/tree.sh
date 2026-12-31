#!/bin/bash
# linux/tree.sh [OUT]: lays out what goes into the AppImage (default build/linux/AppDir), from the parts built and unpacked in build/linux. Nothing of the game goes in: the player's own Deck builds the game code.
# Run from port/ after env.sh. OUT is made anew each time.
O=${1:-build/linux/AppDir}; case "$O" in build/linux/*) ;; *) echo "only below build/linux"; exit 1;; esac
command -v llvm-objcopy > /dev/null || { echo "source env.sh first"; exit 1; }
set -e; rm -rf "$O"; K=$O/k2xpc; mkdir -p $K/lib $K/sdk/include/kz $K/sdk/game $K/sdk/shaders $K/tools $K/toolchain/llvm $K/licenses
KZ_PGO_RT=use bash linux/build.sh | grep -qx "errors: 0" || { echo "the build with counts failed: build/linux/t/log.txt"; exit 1; }
cp build/linux/rt_use/K2XPC $K/; llvm-objcopy --strip-debug $K/K2XPC; cp build/linux/sdl3/out/libSDL3.so.0 $K/lib/ # linux/sdl.sh: takes the desktop's libraries only when they are there
cp runtime/include/kz/*.h $K/sdk/include/kz/; cp runtime/game/game_module.cpp runtime/game/k2xpc_game.def build/linux/gen/exports.cpp linux/game/prefix.h linux/game/setjmp.h $K/sdk/game/; cp runtime/game/shaders/pipelines.k2x $K/sdk/shaders/
cp build/linux/ppurecomp $K/tools/; llvm-objcopy --strip-debug $K/tools/ppurecomp; cp tools/ppurecomp/hooks.txt $K/tools/
C=build/linux/clang-full; mkdir -p $K/toolchain/llvm/{bin,lib,libexec}; cp $C/bin/{clang,clang-19,ld.lld,lld} $K/toolchain/llvm/bin/; cp -r $C/lib/clang $K/toolchain/llvm/lib/; cp $C/libexec/*.so* $K/toolchain/llvm/libexec/; cp -r $C/distro-info/licenses $K/licenses/clang
cp build/linux/ffmpeg/libffh264.so $K/lib/; cp linux/package/licenses/*.txt $K/licenses/; cp online/LICENSE.txt $K/licenses/K2XPC-MP.txt; python linux/tools/howto.py "online/HOW TO PLAY ONLINE.txt" "$K/how to play online.txt"; cp linux/package/THIRD_PARTY.txt $K/
cp linux/package/AppRun linux/package/k2xpc.desktop $O/; python linux/tools/icon.py runtime/res/k2xpc_1024.png $O/k2xpc.png 256; cp $O/k2xpc.png $O/.DirIcon
if find $K -type f | grep -iE "\.(py|pyc|sh)$|python"; then echo "scripts in the package"; exit 1; fi
python tools/package/stamp.py $K | tail -1 | grep -q 54ae8ac1dd29b7809e54eecfa818fab9d8613956c90e69123a5fbb3ea0cf6a48 || echo "NOTE: sdk, tools or the compiler differ from the build of 31 December 2026 (online play): every player builds the game again"
du -sm $K $K/* | sort -n
