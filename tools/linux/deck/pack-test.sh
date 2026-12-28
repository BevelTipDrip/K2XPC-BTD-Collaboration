#!/bin/bash
# In Debian under WSL, after build.sh: the same program once more as an app of its own for the Deck's presenting test (AppRun-test). $1: the folder it goes to.
set -e; H=$(cd "$(dirname "$0")" && pwd); cd ~/k2xpc-deck; cp "$H/AppRun-test" App/AppRun; chmod 755 App/AppRun; sed -i 's/^Name=.*/Name=K2XPC BTD test/' App/k2xpc.desktop
for x in player up prs lean; do [ -e K2XPC-$x ] && cp K2XPC-$x App/k2xpc/K2XPC-$x; done   # beside it, if put there: the players' build (k2xdeck.py --player); the author's version and the pull requests (--program up, prs), with the author's game code
[ -e root-up/game/k2xpc_game.so ] && cp root-up/game/k2xpc_game.so App/k2xpc/k2xpc_game-up.so
mksquashfs App sq-test -all-root -comp zstd -Xcompression-level 15 -b 256K -noappend -no-xattrs -no-progress -quiet; mkdir -p "$1"
cat runtime-x86_64 sq-test > "$1/K2XPC-BTD-test-x86_64.AppImage"; ls -la "$1"; sha256sum "$1/K2XPC-BTD-test-x86_64.AppImage"
