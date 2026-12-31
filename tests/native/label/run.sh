#!/bin/sh
# run.sh [frames] [busy threads]: the main thread's sleep on a label, built for Windows (zig: pip install ziglang) and started (wine)
here=$(cd "$(dirname "$0")" && pwd); r=$here/../../..; d=$(mktemp -d); cd "$r" || exit 1
printf 'LIBRARY api-ms-win-core-synch-l1-2-0.dll\nEXPORTS\nWaitOnAddress\nWakeByAddressAll\nWakeByAddressSingle\n' > $d/s.def; python3 -m ziglang dlltool -m i386:x86-64 -d $d/s.def -l $d/libsynchronization.a
python3 -m ziglang c++ -target x86_64-windows-gnu -std=c++20 -march=x86_64_v3 -O2 -fms-extensions -fno-sanitize=all -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A00000B -DKZ_RUNTIME -Iruntime/include -Iruntime/src -w -o $d/t.exe tests/native/label/label_test.cpp runtime/src/label_wait.cpp -L$d -lsynchronization || exit 1
env -i HOME="$HOME" PATH="$PATH" LANG=C WINEDEBUG=-all WINEPREFIX=$d/wine ${WINE:-/usr/lib/wine/wine64} $d/t.exe ${1:-40000} ${2:-0} | tail -1
