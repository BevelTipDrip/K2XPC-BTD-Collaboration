#!/bin/bash
# Upstream's SPURS suite on Linux with a branch of ours, in Debian under WSL (clang 19, lld, SDL3, freetype and Vulkan headers): builds in /tmp (memory), runs with the series off and on, removes everything.
# In one call, as WSL stops when idle and /tmp goes with it. Some two minutes. From Git Bash on Windows, S being a folder with "git archive <branch>" unpacked, U the checkout (generated/ of the same branch):
#   MSYS_NO_PATHCONV=1 wsl.exe -d Debian -- bash /mnt/c/.../kb/tools/linux/all.sh <S> <U>/generated <U>/build/pkg/gpu/util_shaders.inc /mnt/c/VulkanSDK/<version>/Include <.../EBOOT.elf>      (all as /mnt/c paths)
# Links with unresolved symbols ignored (FFmpeg's decoder is not there): good for this suite, not for the program. The runtime's objects go before the game's: both hold res_table, the first one counts.
# Written 2026-12-24 (upstream-contributions).
H=$(dirname "$0"); bash "$H/suite.sh" "$1" "$2" "$3" "$4" || exit 1; bash "$H/link.sh" "$5"; cd /tmp/k2x-lin/s; echo "--- on"; tail -12 o/on.log | cut -c1-160; echo "--- off"; tail -3 o/off.log | cut -c1-160; rm -rf /tmp/k2x-lin
