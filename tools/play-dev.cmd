@echo off
rem Starts the development build (build\svc\kz2.exe, made by kb\tools\build.sh) on the update's EBOOT, without the launcher.
rem Started alone, kz2.exe or K2XPC.exe opens the launcher, which builds the game code itself and needs the player package
rem (tools\package\make_package.sh: tools\, sdk\, toolchain\ beside the exe); a development build has its game module from
rem CMake already (runtime\src\main.cpp). Made 2026-12-22 after upstream's "Play Killzone 2.cmd".
rem F11 or Alt+Enter: window or fullscreen. F9: a bug report into bug_reports. Messages: last_run.log in the code folder.
rem Do not use the launcher's UPDATE button on a development build: it installs the release beside the running exe.
setlocal
cd /d "%~dp0..\..\K2XPC-BTD-Collaboration" || exit /b 1
if not exist build\svc\kz2.exe echo No build\svc\kz2.exe: run "sh kb/tools/build.sh" from Git Bash first. & pause & exit /b 1
rem ..\BCES00081 is the junction to the update; the disc is found beside it (kb docs\building-and-tools.md, "Game files").
if not exist ..\BCES00081\USRDIR\EBOOT.elf echo No ..\BCES00081\USRDIR\EBOOT.elf: see kb docs\building-and-tools.md. & pause & exit /b 1
set KZ_FOCUS=1
set KZ_BUGS=bug_reports
echo Killzone 2 (development build) is running. If it stops by itself, the reason is at the end of last_run.log.
build\svc\kz2.exe "..\BCES00081\USRDIR\EBOOT.elf" userdata 2> last_run.log
if errorlevel 1 (findstr /c:"FATAL" last_run.log & pause)
