#!/bin/sh
# The two steps of the first start that are in K2XPC.exe (tools/setup) against the Python scripts they were written from: every file they write, byte for byte. A change goes into both.
#   the SPU recompiler:        --recompile-spu  (tools/spurecomp/spu_*.cpp)  against tools/spurecomp/spurecomp.py   (its report.json is for development only)
#   the shaders' collection:   --collect-shaders (tools/setup/collect.cpp)   against tools/shaders/prepare.py: with nothing there yet, with map packs, and adding to a pipeline list that is there
# Usage: same.sh [K2XPC.exe or kz2.exe]     GAME= the disc's data_ps3.psarc, UPDATE= the update's USRDIR, PACKS= the folder of the map packs
cd "$(dirname "$0")/../.." || exit 1; X=${1:-build/svc/kz2.exe}; U=${UPDATE:-../BCES00081/USRDIR}; G=${GAME:-../Killzone 2  BCES00081/PS3_GAME/USRDIR/data_ps3.psarc}; K=${PACKS:-../DLC FIles/BCES00081 DLC/USRDIR}; W=build/setup_same; bad=0
rm -rf $W; mkdir -p $W/py $W/our $W/s_py $W/s_our; E=$U/EBOOT.elf
python -B tools/spurecomp/spurecomp.py "$E" $W/py --jobs 6 > $W/py.log 2>&1 & "$X" --recompile-spu "$E" $W/our --jobs 6 > $W/our.log 2>&1 || { tail -3 $W/our.log; exit 1; }; wait; rm -f $W/py/report.json
diff -r $W/py $W/our > $W/diff.txt && echo "SPU: $(ls $W/our | wc -l) files, all the same" || { echo "SPU: different"; head -5 $W/diff.txt; bad=1; }
set -- --jobs 8 --patches "$U/patch_data_ps3"; for n in 1 2 3; do [ -f "$K/dlc_${n}_data_ps3.psarc" ] && set -- "$@" --pack $n "$K/dlc_${n}_data_ps3.psarc"; done
for t in new more; do
    if [ $t = more ]; then mkdir -p $W/s_py/more $W/s_our/more; for d in s_py s_our; do head -c 4000000 $W/s_py/new/pipelines.bin > $W/$d/more/pipelines.bin; done; set -- --jobs 8; fi # half a list, without patches and packs
    python -B tools/shaders/prepare.py "$G" "$E" runtime/game/shaders/pipelines.k2x $W/s_py/$t/programs.bin $W/s_py/$t "$@" > $W/s_py/$t.log 2>&1 & "$X" --collect-shaders "$G" "$E" runtime/game/shaders/pipelines.k2x $W/s_our/$t/programs.bin $W/s_our/$t "$@" > $W/s_our/$t.log 2>&1 || { tail -3 $W/s_our/$t.log; exit 1; }; wait
    diff -r $W/s_py/$t $W/s_our/$t > $W/diff.txt && echo "shaders, $t: all the same ($(tail -1 $W/s_our/$t.log | tr -d '\r'))" || { echo "shaders, $t: different"; head -5 $W/diff.txt; bad=1; }
done; exit $bad
