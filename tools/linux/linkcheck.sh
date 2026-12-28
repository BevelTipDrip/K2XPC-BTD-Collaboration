#!/bin/bash
# Does a branch build and link for Linux with upstream's own scripts? In Debian under WSL, after deck/prepare.sh (its sysroot and libraries are used). For branches meant for upstream: nothing is corrected here,
# so a hook that linux/game/exports.py does not understand shows up. $1: "git archive <branch>" (.tar); $2: util_shaders.inc of a Windows build of the same shaders; $3: a Vulkan SDK. Keeps its objects in
# ~/k2xpc-deck/pr: the first branch takes three minutes, the next ones only what differs. From Git Bash:
#   MSYS_NO_PATHCONV=1 wsl.exe -d Debian -- bash /mnt/c/.../kb/tools/linux/linkcheck.sh /mnt/c/.../branch.tar /mnt/c/.../util_shaders.inc /mnt/c/VulkanSDK/<version>
set -e; D=~/k2xpc-deck; P=$D/pr; mkdir -p $P/src $P/new; rm -rf $P/new; mkdir $P/new; tar xf "$1" -C $P/new; cp "$2" $P/util_shaders.inc.new; cmp -s $P/util_shaders.inc.new $P/util_shaders.inc || cp $P/util_shaders.inc.new $P/util_shaders.inc
export VULKAN_SDK=$3; cd $P/src; mkdir -p build/linux/{gpu,ffmpeg,t,gen,rt_use} bin
[ -e build/linux/sysroot ] || { ln -s $D/sysroot build/linux/sysroot; ln -s $D/ffmpeg-7.1.1 build/linux/ffmpeg-src; cp $D/AppDir/k2xpc/lib/libffh264.so build/linux/ffmpeg/; printf '#!/bin/sh\nexec ld.lld "$@"\n' > bin/ld.lld.exe; chmod +x bin/ld.lld.exe; }
( cd $P/new && find . -type f ) | while read -r f; do cmp -s "$P/new/$f" "$f" || { mkdir -p "$(dirname "$f")"; cp "$P/new/$f" "$f"; }; done   # only what differs, so that ninja keeps the rest
( find . -type f -not -path './build/*' -not -path './bin/*' ) | while read -r f; do [ -e "$P/new/$f" ] || rm "$f"; done
export PATH=$PWD/bin:$PATH SR=build/linux/sysroot; export CI=$(clang -print-resource-dir)/include G14=$SR/usr/lib/gcc-14; export CX=$G14/x86_64-linux-gnu/include/c++/14 GL=$G14/lib/gcc/x86_64-linux-gnu/14
export LX="--target=x86_64-linux-gnu --sysroot=$SR -nostdinc -nostdinc++ -isystem $CX -isystem $CX/x86_64-linux-gnu -isystem $CI -isystem $SR/usr/include/x86_64-linux-gnu -isystem $SR/usr/include"
sed "s#^p('rule glsl.*#p('rule glsl\\\\n  command = cp $P/util_shaders.inc \$out\\\\n  description = shaders')#" linux/ninja.py > build/linux/ninja-here.py; cp build/linux/ninja-here.py linux/ninja-here.py; KZ_PGO_RT=use python3 linux/ninja-here.py; rm linux/ninja-here.py
sed -i "s#-l:libSDL3.so.0#$D/lib/libSDL3.so.0#" build/linux/rt_use/build.ninja; t0=$(date +%s)
if ninja -f build/linux/rt_use/build.ninja -k 0 > build/linux/t/log.txt 2>&1; then echo "links: $(grep -c '^\[' build/linux/t/log.txt) steps, $(( $(date +%s) - t0 )) s, $(ls -la build/linux/rt_use/K2XPC | awk '{print $5}') bytes"
else echo "DOES NOT BUILD:"; grep -E 'error|undefined' build/linux/t/log.txt | sort -u | head -20 | cut -c1-240; exit 1; fi
