# bash tests/longjmp/run.sh  (needs build/tools/ppurecomp.exe)
set -e; cd "$(dirname "$0")/../.."; . ./env.sh; W=build/tests/longjmp; mkdir -p $W
python tests/longjmp/make_elf.py "${EBOOT:-../BCES00081/USRDIR/EBOOT.elf}" $W/t.elf
./build/tools/ppurecomp.exe $W/t.elf $W/gen
clang-cl -nologo -std:c++20 -O2 -EHs-c- -MT -W0 -march=x86-64-v3 -clang:-ffp-contract=off -fno-strict-aliasing -Iruntime/include tests/longjmp/harness.cpp runtime/src/jump.cpp $W/gen/ppu_*.cpp -Fe$W/t.exe -Fo$W/
$W/t.exe
