#!/bin/sh
# K2XPC's two builds on this PC, every step in upstream's order (docs/BUILD.md, tools/bench/gen.sh, docs/GRAPHICS.md,
# tools/package in the code). From Git Bash, in <workspace>:
#
#   sh kb/tools/build.sh [all | generate | shaders | configure | build [TARGET ...] | package]      (default: all)
#
#   The development build: build/$B (default build/svc), kz2.exe and k2xpc_game.dll; started by kb/tools/play-dev.cmd.
#   The player build: build/package/K2XPC, K2XPC.exe with its launcher, as players get it; its game code is built by
#   the launcher. Each has its own settings, saves and shader cache. First run of all 2026-12-22: 2 minutes.
#
#   generate   the recompilers: ppurecomp (built first), nidgen.py, spurecomp, into generated/
#   shaders    tools/shaders/extract.py and pack.py into gamedata/shaders/programs.bin
#   configure  CMake into build/$B
#   build      Ninja in build/$B: kz2 and k2xpc_game, or the targets named (services_tests, rsx_tests, ...)
#   all        generate, shaders, configure, build (the development build)
#   package    the player build: upstream's toolchain once (get_toolchain.sh: LLVM 19.1.5, Python 3.12, checked), then
#              make_package.sh (build/pkg, profile-guided) into a new folder; the player's own things (userdata, game,
#              k2xpc.cfg, UPDATE AND GAME DATA HERE: what upstream's updater never writes) move from the old package
#              into it, and the old one is kept as build/package/K2XPC.previous. Not while K2XPC runs.
#
# B: the build folder's name, default svc (what tests/services and tools/bench/sands.py use). PY: the folder of the
# Python 3 that upstream's scripts call as `python` (default: the newest `py -3`; the `python` on this PC's PATH is 3.8).
# The game comes through <workspace>/BCES00081 and "<workspace>/Killzone 2  BCES00081", the junctions upstream's
# scripts expect (kb docs/building-and-tools.md, "Game files"). Logs: build/<step>.log in the code. Never starts the game.
set -e
SELF=$(cd "$(dirname "$0")" && pwd)/$(basename "$0")
W=$(cd "$(dirname "$0")/../.." && pwd)
cd "$W/${CODE:-K2XPC-BTD-Collaboration}"   # CODE: another checkout beside this one, such as K2XPC-upstream
B=${B:-svc}
PY=${PY:-$(py -3 -c "import os, sys; print(os.path.dirname(sys.executable))")}
export PATH="$(cygpath -u "$PY"):$PATH"
. ./env.sh
step() { echo "$(date +%H:%M:%S) $*"; }
log() { "$@" > "build/$LOG.log" 2>&1 || { tail -25 "build/$LOG.log"; echo "failed: see build/$LOG.log"; exit 1; }; }

generate() {
    [ -f ../BCES00081/USRDIR/EBOOT.elf ] || { echo "no ../BCES00081/USRDIR/EBOOT.elf: see kb docs/building-and-tools.md"; exit 1; }
    step "ppurecomp: build"; mkdir -p build/tools
    LOG=ppurecomp-build log clang-cl -nologo -std:c++20 -O2 -EHsc -D_CRT_SECURE_NO_WARNINGS tools/ppurecomp/main.cpp \
        tools/ppurecomp/emit.cpp tools/ppurecomp/regs.cpp -Febuild/tools/ppurecomp.exe -Fobuild/tools/
    step "ppurecomp: the update's EBOOT.elf into generated/ppu"
    LOG=ppurecomp log ./build/tools/ppurecomp.exe ../BCES00081/USRDIR/EBOOT.elf generated/ppu tools/ppurecomp/hooks.txt
    step "nidgen"; LOG=nidgen log python tools/nidgen.py generated/ppu/ppu_table.cpp tools/names.txt runtime/src/nid_names.inc
    step "spurecomp: the SPU programs into generated/spu"; LOG=spurecomp log bash tools/spurecomp/run.sh
}
shaders() {
    step "shaders: extract and pack"; mkdir -p gamedata/shaders
    LOG=shaders log python tools/shaders/extract.py "../Killzone 2  BCES00081/PS3_GAME/USRDIR/data_ps3.psarc" \
        ../BCES00081/USRDIR/EBOOT.elf gamedata/shaders/shaders.pkl --jobs 8
    LOG=shaders-pack log python tools/shaders/pack.py gamedata/shaders/shaders.pkl gamedata/shaders/programs.bin
}
configure() {
    step "cmake: build/$B"
    LOG=cmake-$B log cmake -S . -B "build/$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl
}
build() {
    [ -f "build/$B/build.ninja" ] || configure
    step "ninja: build/$B ${*:-kz2 k2xpc_game}"; LOG=ninja-$B log ninja -C "build/$B" ${*:-kz2 k2xpc_game}
}
# A folder rename on Windows fails while something holds a file in it for a moment (on 2026-12-22 the first rename of a
# fresh package: "Permission denied", fine a little later; antivirus scanning the new .exe files [inferred]).
move() { for i in 1 2 3 4 5 6 7 8 9 10; do mv "$1" "$2" 2>/dev/null && return 0; sleep 2; done; mv "$1" "$2"; }
package() {
    P=build/package/K2XPC; NEW=build/package/K2XPC.new; OLD=build/package/K2XPC.previous
    # the player of SPU jobs (k2xtapes.py) has the same name and does not count
    if tasklist //FI "IMAGENAME eq K2XPC.exe" 2>/dev/null | grep -qi K2XPC.exe && ! powershell -NoProfile -Command "if (Get-CimInstance Win32_Process -Filter \"Name='K2XPC.exe'\" | Where-Object { \$_.CommandLine -notmatch '--play-tapes' }) { exit 1 }"; then echo "K2XPC.exe is running: close it first"; exit 1; fi
    if [ ! -x build/toolchain/llvm/bin/clang-cl.exe ] || [ ! -x build/toolchain/python/python.exe ]; then
        step "toolchain: LLVM 19.1.5 and Python 3.12 into build/toolchain (tools/package/get_toolchain.sh)"
        LOG=toolchain log sh tools/package/get_toolchain.sh
    fi
    [ -x build/tools/ppurecomp.exe ] || generate
    rm -rf "$NEW"
    step "package: make_package.sh into $NEW"; LOG=package log sh tools/package/make_package.sh build/pkg "$NEW"
    [ -x "$NEW/K2XPC.exe" ] || { echo "make_package.sh made no $NEW/K2XPC.exe: see build/package.log"; exit 1; }
    if [ -d "$P" ]; then
        step "package: the player's own things into the new package"
        for f in userdata game k2xpc.cfg "UPDATE AND GAME DATA HERE"; do
            if [ -e "$P/$f" ]; then rm -rf "$NEW/$f"; move "$P/$f" "$NEW/$f"; fi
        done
        rm -rf "$OLD"; move "$P" "$OLD"
    fi
    move "$NEW" "$P"; step "package: $P"
}

what=${1:-all}; [ $# -gt 0 ] && shift
case "$what" in
    all) generate; shaders; configure; build ;;
    generate) generate ;; shaders) shaders ;; configure) configure ;; build) build "$@" ;; package) package ;;
    *) sed -n '2,24p' "$SELF"; exit 2 ;;
esac
step "done"
