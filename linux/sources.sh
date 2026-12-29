#!/bin/bash
# linux/sources.sh: the sources that ninja.py compiles in and that are not ours: fetched, checked, unpacked into build/linux/<name>-src. Once, from port/
#   Mbed TLS: online play (linux/src/wincrypt.cpp); linux/mbedtls says which parts of it
#   Opus: voice chat (runtime/src/voice.cpp), the same as in CMakeLists.txt
set -e; B=build/linux
get() { # name, file, sha256, address
    [ -e $B/$1-src/.whole ] && return; mkdir -p $B/dl/$1 $B/$1-src; [ -e $B/dl/$1/$2 ] || curl -fsSL -o $B/dl/$1/$2 "$4"
    echo "$3  $B/dl/$1/$2" | sha256sum -c --quiet || { rm -f $B/dl/$1/$2; exit 1; }; tar xf $B/dl/$1/$2 -C $B/$1-src --strip-components=1; touch $B/$1-src/.whole; }
get mbedtls mbedtls-4.1.2.tar.bz2 392215e5e4846df04e2f4c4516079303bd73edde837d8f3e68fb4d4d7ddf0126 https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-4.1.2/mbedtls-4.1.2.tar.bz2
get opus opus-1.5.2.tar.gz 65c1d2f78b9f2fb20082c38cbe47c951ad5839345876e46941612ee87f9a7ce1 https://downloads.xiph.org/releases/opus/opus-1.5.2.tar.gz
