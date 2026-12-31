#!/bin/sh
# run.sh [frames]: the runtime's own scheduler (spurs.cpp) with a made-up job manager, built for Windows (zig: pip install ziglang) and started (wine). As in the game: KZ_ASIDE=0, four task workers.
here=$(cd "$(dirname "$0")" && pwd); r=$here/../../..; d=$(mktemp -d); cd "$r" || exit 1
printf 'LIBRARY api-ms-win-core-synch-l1-2-0.dll\nEXPORTS\nWaitOnAddress\nWakeByAddressAll\nWakeByAddressSingle\n' > $d/s.def; python3 -m ziglang dlltool -m i386:x86-64 -d $d/s.def -l $d/libsynchronization.a
python3 -m ziglang c++ -target x86_64-windows-gnu -std=c++20 -march=x86_64_v3 -O2 -fms-extensions -fno-sanitize=all -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A00000B -DKZ_RUNTIME -Iruntime/include -Iruntime/src -DKZ_SPEED_LOG -w -o $d/t.exe tests/native/helpers/helpers_test.cpp tests/native/helpers/stubs.cpp tests/native/numbers/stubs.cpp runtime/src/spu.cpp runtime/src/shares.cpp runtime/src/spurs.cpp runtime/src/room.cpp runtime/src/beside.cpp -L$d -lsynchronization -lwinmm || exit 1
env -i HOME="$HOME" PATH="$PATH" LANG=C WINEDEBUG=-all WINEPREFIX=$d/wine KZ_ASIDE=0 KZ_TASK_WORKERS=4 ${WINE:-/usr/lib/wine/wine64} $d/t.exe ${1:-300} | tail -1
