#!/bin/sh
# run.sh: the three tests of this folder with the runtime's own spu.cpp and shares.cpp, built for Windows (zig: pip install ziglang) and started (wine: with an empty environment, or its version 9 falls over).
here=$(cd "$(dirname "$0")" && pwd); r=$here/../../..; d=$(mktemp -d); cd "$r" || exit 1
printf 'LIBRARY api-ms-win-core-synch-l1-2-0.dll\nEXPORTS\nWaitOnAddress\nWakeByAddressAll\nWakeByAddressSingle\n' > $d/s.def; python3 -m ziglang dlltool -m i386:x86-64 -d $d/s.def -l $d/libsynchronization.a
for t in numbers late trial; do python3 -m ziglang c++ -target x86_64-windows-gnu -std=c++20 -march=x86_64_v3 -O2 -fms-extensions -fno-sanitize=all -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A00000B -DKZ_RUNTIME -Iruntime/include -Iruntime/src -DKZ_SPEED_LOG -w -o $d/$t.exe tests/native/numbers/${t}_test.cpp tests/native/numbers/stubs.cpp runtime/src/spu.cpp runtime/src/shares.cpp -L$d -lsynchronization -lwinmm || exit 1; done
run() { env -i HOME="$HOME" PATH="$PATH" LANG=C WINEDEBUG=-all WINEPREFIX=$d/wine $1 ${WINE:-/usr/lib/wine/wine64} $2 $3 $4 | tail -${5:-1}; }
echo "as before:"; run KZ_NUMBERS=0 $d/numbers.exe 2 60; echo "now:"; run KZ_NUMBERS=1 $d/numbers.exe 2 300; echo "one who joins too late:"; run KZ_NUMBERS=1 $d/late.exe "" "" 2; echo "past the first store:"; run KZ_NUMBERS=1 $d/trial.exe "" "" 4
