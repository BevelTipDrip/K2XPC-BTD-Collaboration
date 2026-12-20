@echo off
rem build.cmd <cmake source dir> <build dir> [jobs] [build args] - clang-cl + Ninja, Release. Extra cmake -D options: KZ_CMAKE_ARGS
set BT=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools
call "%BT%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
set "PATH=%BT%\VC\Tools\Llvm\x64\bin;%BT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%BT%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
set J=%3
if "%J%"=="" set J=5
cmake -S %1 -B %2 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl %KZ_CMAKE_ARGS% >"%~2.cfg.log" 2>&1 || (type "%~2.cfg.log" & exit /b 1)
cmake --build %2 -j %J% %4 %5 %6 %7
