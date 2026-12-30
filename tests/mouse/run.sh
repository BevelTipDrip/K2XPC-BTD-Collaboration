#!/bin/bash
# The mouse's way over time and the even cut: no game, no window
set -e; cd "$(dirname "$0")/../.."; . ./env.sh; W=build/tests/mouse; mkdir -p $W
clang-cl -nologo -std:c++20 -O2 -EHsc -W3 -D_CRT_SECURE_NO_WARNINGS tests/mouse/test.cpp -Fe$W/test.exe -Fo$W/ 2>&1 | grep -E "error|warning" || true
$W/test.exe
