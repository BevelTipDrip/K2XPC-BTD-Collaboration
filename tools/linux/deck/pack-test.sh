#!/bin/bash
# In Debian under WSL, after build.sh: the same program once more as an app of its own for the Deck's presenting test (AppRun-test). $1: the folder it goes to.
set -e; H=$(cd "$(dirname "$0")" && pwd); cd ~/k2xpc-deck; cp "$H/AppRun-test" App/AppRun; chmod 755 App/AppRun; sed -i 's/^Name=.*/Name=K2XPC BTD test/' App/k2xpc.desktop
[ -e K2XPC-player ] && cp K2XPC-player App/k2xpc/K2XPC-player   # the players' build beside it, if one was put there (k2xdeck.py --player)
mksquashfs App sq-test -all-root -comp zstd -Xcompression-level 15 -b 256K -noappend -no-xattrs -no-progress -quiet; mkdir -p "$1"
cat runtime-x86_64 sq-test > "$1/K2XPC-BTD-test-x86_64.AppImage"; ls -la "$1"; sha256sum "$1/K2XPC-BTD-test-x86_64.AppImage"
