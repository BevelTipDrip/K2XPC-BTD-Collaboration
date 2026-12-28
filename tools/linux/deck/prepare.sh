#!/bin/bash
# Once, in Debian under WSL (clang 19, lld, ninja, squashfs-tools): what building for the Steam Deck needs, in ~/k2xpc-deck. $1: a folder with, downloaded and checked against their sums,
#   K2XPC-x86_64.AppImage        upstream's release: compiler, Python, SDL and the film decoder come from it, so that only what is ours is made here
#   sniper-sdk-sysroot.tar.gz    com.valvesoftware.SteamRuntime.Sdk-amd64,i386-sniper-sysroot.tar.gz from repo.steampowered.com/steamrt-images-sniper/snapshots (1.2 GB; an old C library, so the program starts on the Deck)
#   ffmpeg-7.1.1.tar.xz          its headers
set -e; DL=$1; D=~/k2xpc-deck; mkdir -p $D/lib; cd $D; cp "$DL/K2XPC-x86_64.AppImage" up.AppImage; chmod +x up.AppImage; O=$(./up.AppImage --appimage-offset); rm -rf AppDir; unsquashfs -q -n -d AppDir -o $O up.AppImage > /dev/null; head -c $O up.AppImage > runtime-x86_64; cp AppDir/k2xpc/lib/libSDL3.so.0 lib/
[ -d ffmpeg-7.1.1 ] || tar xJf "$DL/ffmpeg-7.1.1.tar.xz"; rm -rf sysroot; mkdir sysroot; tar xzf "$DL/sniper-sdk-sysroot.tar.gz" -C sysroot; [ -d sysroot/files/usr ] && { mv sysroot/files sr2; rm -rf sysroot; mv sr2 sysroot; }
# links with a full path lead to this Debian's own, newer files: turned to the package's; and the loader where the linker looks for it
cd sysroot; while IFS= read -r l; do t=$(readlink "$l"); case "$t" in /*) { [ -e "$PWD$t" ] || [ -L "$PWD$t" ]; } && ln -sfn "$(realpath -m -s --relative-to="$(dirname "$l")" "$PWD$t")" "$l";; esac; done < <(find usr/lib usr/lib64 lib lib64 usr/include -type l 2>/dev/null)
mkdir -p lib64; [ -e lib64/ld-linux-x86-64.so.2 ] || ln -sf ../usr/lib/x86_64-linux-gnu/ld-linux-x86-64.so.2 lib64/ld-linux-x86-64.so.2; echo ready
