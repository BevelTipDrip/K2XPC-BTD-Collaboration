#!/bin/sh
# Differential test of the PPU recompiler against tests/ppu/model.py.
# usage: tests/ppu/run.sh [seed]
# environment:
#   EBOOT  executable whose instructions are covered (default: the v1.00 game)
#   WORK   work directory, relative to the project (default build/tests/ppu)
#   TOOL, INC   recompiler sources and runtime include directory, pointed at altered copies by mutate.py
#   REUSE  keep the cases that are already in WORK
set -e
cd "$(dirname "$0")/../.."
. ./env.sh
SEED=${1:-1}
TOOL=${TOOL:-tools/ppurecomp}
INC=${INC:-runtime/include}
EBOOT=${EBOOT:-../BCES00081/USRDIR/EBOOT.elf}
W=${WORK:-build/tests/ppu}
CXX="clang-cl -nologo -std:c++20 -EHsc -D_CRT_SECURE_NO_WARNINGS"
PPU="-O2 -march=x86-64-v3 -clang:-ffp-contract=off -fno-strict-aliasing -GS- -EHs-c- -W0"   # as in CMakeLists.txt
mkdir -p "$W"
rm -f "$W"/snip?.cpp "$W"/snip?.obj "$W/harness.exe" "$W/ppurecomp.exe" "$W/result.txt"
$CXX -O2 "$TOOL/main.cpp" "$TOOL/emit.cpp" "$TOOL/regs.cpp" "-Fo$W/" "-Fe$W/ppurecomp.exe"
if [ -z "$REUSE" ]; then
    "$W/ppurecomp.exe" --words "$EBOOT" "$W/words.txt"
    python tests/ppu/gen.py "$W/words.txt" "$W" "$SEED"
    split -n l/4 -d "$W/snippets.txt" "$W/part"
fi
pids=
for i in 0 1 2 3; do
    ( "$W/ppurecomp.exe" --snippets "$W/part0$i" "$W/snip$i.cpp" &&
      $CXX $PPU -c "-I$INC" -DKZ_SNIPPETS=kz_snippets$i "$W/snip$i.cpp" "-Fo$W/snip$i.obj" ) & pids="$pids $!"
done
for p in $pids; do wait "$p"; done
$CXX -O2 -march=x86-64-v3 "-I$INC" tests/ppu/harness.cpp "$W"/snip?.obj "-Fo$W/" "-Fe$W/harness.exe"
"$W/harness.exe" "$W/cases.bin" > "$W/result.txt" || python tests/ppu/report.py "$W"
tail -1 "$W/result.txt"
grep -q '^ran [1-9][0-9]* cases, 0 failed' "$W/result.txt"
