# bash tests/pad/run.sh [live [seconds]]
cd "$(dirname "$0")/../.." && . ./env.sh && mkdir -p build/tests/pad && clang-cl -nologo -std:c++20 -O2 -EHsc -W3 -MT tests/pad/test_pad.cpp runtime/src/ds4.cpp runtime/src/ps3pad.cpp -Febuild/tests/pad/test_pad.exe -Fobuild/tests/pad/ && ./build/tests/pad/test_pad.exe "$@"
