#!/bin/sh
# run.sh: room.cpp (who has which core to himself) against a made-up Windows with 8 cores of two threads: geometry's three threads must each have a core, never the same one, and nobody may go to the queue thread's core.
# Build 148 went out with a comment that had swallowed the line that reserves; this shows it (0 of 200000).
here=$(cd "$(dirname "$0")" && pwd); src=${1:-$here/../../../runtime/src/room.cpp}; d=$(mktemp -d); cp "$src" $d/room.cpp; cp "$here/../../../runtime/src/room.h" $d/
printf '#pragma once\n#include <cstdint>\n#include <atomic>\n#include <algorithm>\nusing u32=uint32_t;using u64=uint64_t;using u8=uint8_t;using s64=int64_t;using u16=uint16_t;\ninline void kz_log(const char*,...){}\n' > $d/runtime.h
printf '#pragma once\ninline unsigned cpu_count(){return 16;}\n' > $d/cpus.h; printf '#pragma once\n#include "runtime.h"\ninline void timeline(const char*,u32,u32){}\n' > $d/gcm.h
${CXX:-g++} -std=c++20 -O1 -w -I $d -I "$here" "$here/room_test.cpp" -o $d/t && $d/t
