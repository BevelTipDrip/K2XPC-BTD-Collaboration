# Source from Git Bash: puts clang-cl, CMake and Ninja on PATH with the MSVC and Windows SDK environment.
VS="/c/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools"
MSVC_VER=14.44.35207
SDK_VER=10.0.26100.0
KIT="C:/Program Files (x86)/Windows Kits/10"
MSVC="C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/MSVC/$MSVC_VER"
CM="$VS/Common7/IDE/CommonExtensions/Microsoft/CMake"
export PATH="$VS/VC/Tools/Llvm/x64/bin:$CM/CMake/bin:$CM/Ninja:/c/Program Files (x86)/Windows Kits/10/bin/$SDK_VER/x64:$VS/VC/Tools/MSVC/$MSVC_VER/bin/Hostx64/x64:$PATH"
export INCLUDE="$MSVC/include;$KIT/Include/$SDK_VER/ucrt;$KIT/Include/$SDK_VER/um;$KIT/Include/$SDK_VER/shared"
export LIB="$MSVC/lib/x64;$KIT/Lib/$SDK_VER/ucrt/x64;$KIT/Lib/$SDK_VER/um/x64"
