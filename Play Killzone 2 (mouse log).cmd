@echo off
rem Starts the port with the mouse log on (see below); otherwise as Play Killzone 2.cmd. F11 or Alt+Enter: window or fullscreen. F9: records this moment for bug fixing (port\bug_reports). Alt+F4 or closing the window quits. Saves are in port\userdata.
cd /d "%~dp0"
rem Update 1.29: the update's EBOOT is started; the game finds the disc folder next to the update (fs.cpp). The game code and shaders
rem are the K2XPC install's (build\package\K2XPC: its launcher builds them, or K2XPC.exe --build-game).
set K2X=build\package\K2XPC
if not exist %K2X%\game\k2xpc_game.dll echo The 1.29 game code is not built: start %K2X%\K2XPC.exe and press BUILD GAME CODE. & pause & exit /b 1
set KZ_FOCUS=1
set KZ_BUGS=bug_reports
rem Mouse log: every mouse movement, view and presented frame with its time (last_run.log), to measure how far the picture trails the mouse.
set KZ_LATENCY=1
set KZ_PROGRAMS=%K2X%\game\shaders\programs.bin
set KZ_GPU_CACHE=%K2X%\userdata\gpu
echo Killzone 2 is running. If it stops by itself, the reason is at the end of last_run.log.
%K2X%\K2XPC.exe "..\BCES00081\USRDIR\EBOOT.elf" userdata 2> last_run.log
if errorlevel 1 (findstr /c:"FATAL" last_run.log & pause)
