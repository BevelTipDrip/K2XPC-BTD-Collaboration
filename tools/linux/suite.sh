#!/bin/bash
# upstream's SPURS suite on Linux, from the sources in $1 and the translated game code in $2; everything in memory (/tmp)
D=/tmp/k2x-lin/s; rm -rf /tmp/k2x-lin; mkdir -p $D; cp -r "$1"/. $D/; cp -r "$2" $D/generated; cd $D || exit 1; mkdir -p o/g build/linux/gpu build/linux/gen; cp "$3" build/linux/gpu/
python3 linux/game/exports.py runtime/game/k2xpc_game.def build/linux/gen || exit 1
VER='-DK2XPC_VERSION="1.1.0"'
export CF="-include linux/include/keywords.h -std=c++20 -O2 -g1 -fno-pie -march=x86-64-v3 -ffp-contract=off -fno-strict-aliasing -ffunction-sections -fdata-sections -pthread -w -DKZ_RUNTIME -DK2XPC_LINUX $VER -Ilinux/include/winlite -Ilinux/include -Iruntime/include -Ibuild/linux/gpu -isystem /usr/include/freetype2 -isystem $4"
export GF="-nostdinc -isystem /usr/lib/clang/19/include -isystem linux/game -include linux/game/prefix.h -fPIC -fvisibility=hidden -std=c++20 -O2 -march=x86-64-v3 -ffp-contract=off -fno-strict-aliasing -fno-math-errno -fno-exceptions -fno-rtti -fno-stack-protector -DKZ_GAME_DLL -D__MM_MALLOC_H -Iruntime/include -w"
grep -oE "\-D[A-Z_]+[^ ]*|-frounding-math|-fdenormal[^ ]*|-fno-slp[^ ]*" linux/ninja.py | sort -u | tr '\n' ' '; echo
rt() { o=o/$(echo $1 | tr / _).o; clang++ $CF -c $1 -o $o 2> $o.err || echo "not compiled: $1: $(grep -m1 error: $o.err | cut -c1-140)"; }; export -f rt
gm() { x="$2"; o=o/g/$(basename $1).o; clang++ $GF $x -I$(dirname $1) -c $1 -o $o 2> $o.err || echo "game code not compiled: $1: $(grep -m1 error: $o.err | cut -c1-160)"; }; export -f gm
t0=$(date +%s)
{ ls runtime/src/*.cpp runtime/src/gpu/*.cpp linux/src/*.cpp | grep -v -E 'runtime/src/(dialogs|display_sync|ds4|launcher|profile|ps3pad|sampler|main)\.cpp'; } | xargs -P 14 -I{} bash -c 'rt {}'
ls generated/ppu/*.cpp | xargs -P 14 -I{} bash -c 'gm {} "-fno-slp-vectorize"'; ls generated/spu/*.cpp | xargs -P 14 -I{} bash -c 'gm {} "-frounding-math -fdenormal-fp-math=preserve-sign"'
gm runtime/game/game_module.cpp; gm build/linux/gen/exports.cpp
clang++ $CF -Wno-unused-function -Iruntime/src -c tests/spurs/test.cpp -o o/test.o 2> o/test.err || { grep -m5 error: o/test.err; exit 1; }
echo "compiled in $(( $(date +%s) - t0 )) s: $(ls o/*.o | wc -l) + $(ls o/g/*.o | wc -l) objects"
