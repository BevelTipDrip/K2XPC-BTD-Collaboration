#!/bin/sh
# K2XPC's development build on this PC, every step in upstream's order (docs/BUILD.md, tools/bench/gen.sh,
# docs/GRAPHICS.md in the code). First run 2026-12-22: all steps in 2 minutes. From Git Bash, in <workspace>:
#
#   sh kb/tools/build.sh [all | generate | shaders | configure | build [TARGET ...]]      (default: all)
#
#   generate   the recompilers: ppurecomp (built first), nidgen.py, spurecomp, into generated/
#   shaders    tools/shaders/extract.py and pack.py into gamedata/shaders/programs.bin
#   configure  CMake into build/$B
#   build      Ninja in build/$B: kz2 and k2xpc_game, or the targets named (services_tests, rsx_tests, ...)
#   all        generate, shaders, configure, build
#
# B: the build folder's name, default svc (what tests/services and tools/bench/sands.py use). PY: the folder of the
# Python 3 that upstream's scripts call as `python` (default: the newest `py -3`; the `python` on this PC's PATH is 3.8).
# The game comes through <workspace>/BCES00081 and "<workspace>/Killzone 2  BCES00081", the junctions upstream's
# scripts expect (kb docs/building-and-tools.md, "Game files"). Logs: build/<step>.log in the code. Never starts the game.
set -e
W=$(cd "$(dirname "$0")/../.." && pwd)
cd "$W/K2XPC-BTD-Collaboration"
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

what=${1:-all}; [ $# -gt 0 ] && shift
case "$what" in
    all) generate; shaders; configure; build ;;
    generate) generate ;; shaders) shaders ;; configure) configure ;; build) build "$@" ;;
    *) sed -n '2,17p' "$0"; exit 2 ;;
esac
step "done"
