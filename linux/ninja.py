"""linux/ninja.py: writes build/linux/build.ninja, the Linux build of the runtime (docs/STEAMDECK.md). Run from port/ in the shell of env.sh; the flags come from linux/tc.sh.
Runtime sources are the same files as on Windows, but for those in WINDOWS_ONLY, whose Linux counterparts are in linux/src."""
import glob, os, sys, subprocess
W = 'dialogs display_sync ds4 launcher local_server mic_windows profile ps3pad sampler two_copies'.split() # on Linux linux/src has what these do
E = os.environ; LX = E['LX']; SR = E['SR']; GL = E['GL']; VK = E.get('VULKAN_SDK', 'C:/VulkanSDK/1.4.363.0').replace('\\', '/')
PGO = E.get('KZ_PGO_RT', ''); OUT = {'gen': 'build/linux/rt_gen', 'use': 'build/linux/rt_use'}.get(PGO, 'build/linux')  # as on Windows (docs/BUILD.md): gen counts, use builds with the counts and across files; only K2XPC
COUNTS = 'tools/pgo/runtime_linux.profdata'
B = OUT + '/obj'; q = lambda s: s.replace(' ', '$ ').replace(':', '$:')
import re
VERSION = re.search(r'"FileVersion",\s*"([0-9]+\.[0-9]+\.[0-9]+)', open('runtime/res/k2xpc.rc', encoding='utf-8', errors='ignore').read())[1]
CF = f'-isystem {VK}/Include {LX} -include linux/include/keywords.h -std=c++20 -O2 -g1 -fno-pie -march=x86-64-v3 -ffp-contract=off -fno-strict-aliasing -ffunction-sections -fdata-sections -pthread -Wall -fno-autolink -Wno-format -Wno-unused-variable -Wno-unused-function -Wno-misleading-indentation -Wno-parentheses -Wno-dangling-else -Wno-unknown-pragmas -Wno-ignored-pragmas -Wno-missing-braces -Wno-sign-compare -Wno-reorder-ctor -Wno-unused-but-set-variable -Wno-char-subscripts -Wno-logical-op-parentheses -Wno-unused-value -Wno-unused-result -Wno-unused-lambda-capture -Wno-unused-private-field -Wno-class-memaccess -Wno-duplicate-decl-specifier -Wno-unknown-warning-option -DKZ_RUNTIME -DK2XPC_LINUX -DK2XPC_VERSION=\\"{VERSION}\\" -Ilinux/include/winlite -Ilinux/include -Iruntime/include -Ibuild/linux/gpu -isystem {SR}/usr/include/freetype2'
CF += {'gen': ' -fprofile-generate -fprofile-update=atomic -DKZ_PGO_RT_GEN', 'use': f' -flto=thin -fprofile-use={COUNTS} -Wno-profile-instr-unprofiled -Wno-profile-instr-out-of-date -Wno-backend-plugin'}.get(PGO, '')
os.makedirs(OUT, exist_ok=True); o = open(OUT + '/build.ninja', 'w', newline='\n'); p = lambda *a: print(*a, file=o)
p('ninja_required_version = 1.8'); p('builddir =', OUT); p('cf =', CF)
p('rule cc\n  command = clang++ $cf $x -MD -MF $out.d -c $in -o $out\n  depfile = $out.d\n  deps = gcc\n  description = $in')
p('rule link\n  command = ld.lld.exe @$out.rsp -o $out\n  rspfile = $out.rsp\n  rspfile_content = $args\n  description = $out')
p('rule glsl\n  command = cmake -DGLSLC=' + VK + '/Bin/glslc.exe -DSRC=runtime/src/gpu/glsl -DOUT=$out -P runtime/src/gpu/glsl/make.cmake\n  description = shaders')
p('build build/linux/gpu/util_shaders.inc: glsl |', ' '.join(q(f.replace('\\', '/')) for f in glob.glob('runtime/src/gpu/glsl/*')))
def cc(src, x='', to=None):
    src = src.replace('\\', '/'); ob = f'{B}/{to or src}.o'; p(f'build {q(ob)}: cc {q(src)} | {q("build/linux/gpu/util_shaders.inc") if "/gpu/" in src else ""}'); 
    if x: p('  x =', x)
    return ob
rt = [f for f in sorted(glob.glob('runtime/src/*.cpp') + glob.glob('runtime/src/gpu/*.cpp')) if f.replace('\\', '/')[len('runtime/src/'):-4] not in W]
OB = {f.replace('\\', '/'): cc(f, '-Ibuild/linux/ffmpeg-src -Ilinux/ffmpeg' if 'h264' in f else '-isystem build/linux/opus-src/include' if f.replace('\\', '/')[len('runtime/src/'):-4] in ('voice', 'mic_check') else '') for f in rt + [f for f in sorted(glob.glob('linux/src/*.cpp')) if 'wincrypt' not in f]}
L = SR + '/usr/lib/x86_64-linux-gnu'
# Mbed TLS (linux/mbedtls says which parts), for linux/src/wincrypt.cpp
M = 'build/linux/mbedtls-src'; T = M + '/tf-psa-crypto'; MD = f'-Ilinux/mbedtls -DMBEDTLS_CONFIG_FILE=<k2tls_config.h> -DTF_PSA_CRYPTO_CONFIG_FILE=<k2tls_crypto.h> -isystem {M}/include -isystem {T}/include -isystem {T}/drivers/builtin/include'
p('mf =', LX.replace('-nostdinc++ ', ''), '-std=c11 -O2 -g1 -fno-pie -march=x86-64-v3 -ffunction-sections -fdata-sections -pthread -w -D_GNU_SOURCE', MD, *(f'-I{d}' for d in [M + '/library'] + [f'{T}/{d}' for d in ('core', 'dispatch', 'platform', 'utilities', 'extras', 'drivers/builtin/src')]))
p('rule mb\n  command = clang $mf -MD -MF $out.d -c $in -o $out\n  depfile = $out.d\n  deps = gcc\n  description = $in'); MB = []
for f in sorted(g.replace('\\', '/') for d in (M + '/library', *(f'{T}/{d}' for d in ('core', 'platform', 'utilities', 'extras', 'drivers/builtin/src'))) for g in glob.glob(d + '/*.c')): MB.append(f'build/linux/obj/mbedtls/{os.path.basename(f)}.o'); p(f'build {MB[-1]}: mb {f}')
OB['linux/src/wincrypt.cpp'] = cc('linux/src/wincrypt.cpp', MD); OB['mbedtls'] = ' '.join(MB)
# Opus, for voice chat (runtime/src/voice.cpp): the files its own lists name, in plain C with floats
OP = 'build/linux/opus-src'; names = lambda f, *w: [n for k in w for n in re.search(rf'^{k}\s*=(.*)$', open(f'{OP}/{f}').read().replace('\\\n', ' '), re.M)[1].split()]
p('of =', LX.replace('-nostdinc++ ', ''), '-std=gnu11 -O2 -g1 -fno-pie -march=x86-64-v3 -ffunction-sections -fdata-sections -w -DOPUS_BUILD -DVAR_ARRAYS -DHAVE_LRINT -DHAVE_LRINTF -DPACKAGE_VERSION=\\"1.5.2\\"', *(f'-I{OP}/{d}' for d in ('include', 'celt', 'silk', 'silk/float', 'src')))
p('rule op\n  command = clang $of -MD -MF $out.d -c $in -o $out\n  depfile = $out.d\n  deps = gcc\n  description = $in'); OO = []
for f in names('opus_sources.mk', 'OPUS_SOURCES', 'OPUS_SOURCES_FLOAT') + names('celt_sources.mk', 'CELT_SOURCES') + names('silk_sources.mk', 'SILK_SOURCES', 'SILK_SOURCES_FLOAT'): OO.append(f'build/linux/obj/opus/{f}.o'); p(f'build {OO[-1]}: op {OP}/{f}')
OB['opus'] = ' '.join(OO)
def link(out, objs, more='', deps=()):
    a = f'--no-dependent-libraries -dynamic-linker /lib64/ld-linux-x86-64.so.2 -no-pie --eh-frame-hdr --build-id=sha1 --gc-sections --icf=safe -O1 -z now -z relro -z noexecstack -z stack-size=16777216 --sysroot={SR} {L}/crt1.o {L}/crti.o {GL}/crtbegin.o {" ".join(objs)} {"build/linux/profrt/libclang_rt.profile.a -u __llvm_profile_runtime" if PGO == "gen" else "--lto-O2" if PGO == "use" else ""} {more} -L{GL} -L{L} -L{SR}/lib/x86_64-linux-gnu --start-group -lstdc++ -lgcc {SR}/lib/x86_64-linux-gnu/libgcc_s.so.1 --end-group -lm -lpthread -ldl -lrt -lc {GL}/crtend.o {L}/crtn.o'
    p(f'build {out}: link {" ".join(objs)} {" ".join(deps)}'); p('  args =', a)
LIBS = '-l:libSDL3.so.0 --allow-shlib-undefined -rpath $$ORIGIN/lib -l:libfreetype.a -l:libpng16.a -l:libbrotlidec.a -l:libbrotlicommon.a -l:libz.a -l:libbz2.a -lvulkan'
import json
if os.path.exists('linux/targets.py'): exec(open('linux/targets.py').read())
if PGO: p(f'default {OUT}/K2XPC')
p('build objs: phony', ' '.join(OB.values())); o.close()
