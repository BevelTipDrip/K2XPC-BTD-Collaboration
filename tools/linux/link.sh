#!/bin/bash
cd /tmp/k2x-lin/s || exit 1; { echo o/test.o; ls o/*.o | grep -v "^o/test.o"; ls o/g/*.o; } > o/list
clang++ -no-pie -fuse-ld=lld -Wl,--no-dependent-libraries -Wl,--gc-sections -Wl,--unresolved-symbols=ignore-all -Wl,-z,stack-size=16777216 -pthread @o/list -o spurs_tests -lSDL3 -lfreetype -lpng -lz -lvulkan -ldl -lrt -lm 2> o/link.err; ls -la spurs_tests 2>/dev/null | awk '{print "linked,",$5,"bytes"}'; grep -m8 'error' o/link.err | cut -c1-200
[ -x spurs_tests ] || exit 1
python3 tests/spurs/make_data.py /tmp/k2x-lin/inflate.bin > /dev/null
E="$1"; ( KZ_ASIDE=2 KZ_RAY_SPLIT=0 KZ_LIGHTS_EARLY=0 KZ_RAY_MEMORY=0 KZ_PARTICLE_FEEDERS=1 KZ_SKIN=0 KZ_LIST_HALVES=0 timeout 200 ./spurs_tests "$E" /tmp/k2x-lin/inflate.bin > o/off.log 2>&1; echo "series switched off: exit $?, $(tail -1 o/off.log | cut -c1-150)" ) & ( KZ_FRAMES_AHEAD=2 timeout 200 ./spurs_tests "$E" /tmp/k2x-lin/inflate.bin > o/on.log 2>&1; echo "series on: exit $?, $(tail -1 o/on.log | cut -c1-150)" ) & wait; grep -h -i 'fatal\|fail' o/on.log o/off.log | grep -v ' 0 fail' | head -5
