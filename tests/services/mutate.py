"""Checks that the service tests notice mistakes: builds the runtime with one deliberate error at a time and expects a failure.
usage: mutate.py [build dir]   (after tests/services/run.sh, in the same environment)"""
import glob, os, shutil, subprocess, sys

root = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
B = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, 'build', 'svc'))
EBOOT = os.path.join(root, '..', 'Killzone 2  BCES00081', 'PS3_GAME', 'USRDIR', 'EBOOT.elf')
# file, original text, replacement, test that must fail
M = [
    ('save_store.cpp', 'at("mark complete");', 'fs::remove_all(root_ / name_, ec); at("mark complete");', 'store'),  # old save deleted before the new one is in place
    ('save_store.cpp', 'if (fs::exists(neu, ec)) {', 'if (false) {', 'store'),                                        # finished save not picked up after a crash
    ('savedata.cpp', 'if (saving) store().abort(); return failed(r); }', 'if (saving) store().commit(); return failed(r); }', 'savedata'),
    ('savedata.cpp', 'st64(P(o + 8), sz);', 'st32(P(o + 8), (u32)sz);', 'savedata'),
    ('audio_out.cpp', 'c[0] = b[0] + M3 * (b[2] + b[4] + b[6]);', 'c[0] = b[0] + M3 * (b[2] + b[4]);', 'mix'),
    ('audio_out.cpp', 'std::clamp(e * 0.5, -0.005, 0.005)', '0.0', 'clock'),                                          # clock does not follow the sound card
    ('audio.cpp', 'p.tick++; u32 b = (u32)(p.tick % p.blocks);', 'p.tick += 2; u32 b = (u32)(p.tick % p.blocks);', 'ring'),
    ('ac3.cpp', 'd < 178 ? 2', 'd < 177 ? 2', 'ac3'),                                                                 # one wrong entry in one table
    ('ac3.cpp', 'default: m[0] = -k * norm;', 'default: m[0] = k * norm;', 'ac3'),                                    # ordinary instead of matrix fold-down
    ('h264.cpp', 'kr = hd ? 1.5748f', 'kr = hd ? 1.402f', 'video'),
    ('h264.cpp', 'ys = 255.0f / 219', 'ys = 1.0f', 'video'),                                                          # studio range passed on
    ('codecs.cpp', 'st32(P(a + 20), t.pts[1]);', 'st32(P(a + 16), t.pts[1]);', 'video'),
    ('trophy.cpp', 'if (!save()) {', 'if (false) {', 'trophies'),
    ('imports.cpp', 'return ESRCH_; } // never created', '} // never created', 'system'),                               # blocks for ever
    ('offline.cpp', 'st32(P(o + 4), 0x80130190);', 'st32(P(o + 4), 0);', 'system'),                                   # claims to be online
    ('fiber.cpp', 'v.host == me && still_saved(s, c)', 'v.host == me', 'fibers'),
]
flags = ('-nologo -TP -EHsc -O2 -DNDEBUG -std:c++20 -MT -march=x86-64-v3 -clang:-ffp-contract=off -fno-strict-aliasing -W0 -D_CRT_SECURE_NO_WARNINGS').split()
objs = glob.glob(B + '/CMakeFiles/services_tests.dir/**/*.obj', recursive=True) + glob.glob(B + '/CMakeFiles/kz_ppu.dir/**/*.obj', recursive=True) + glob.glob(B + '/**/kz_spu.lib', recursive=True) + glob.glob(B + '/kz_gpu.lib')
vulkan = glob.glob(os.environ.get('VULKAN_SDK', 'C:/VulkanSDK/*') + '/Lib/vulkan-1.lib')[-1:]
missed, env = 0, dict(os.environ, KZ_MUTE='1')
for k, (file, old, new, test) in enumerate(M):
    d = os.path.join(B, 'mutant'); shutil.rmtree(d, ignore_errors=True); shutil.copytree(root + '/runtime', d + '/runtime')
    f = os.path.join(d, 'runtime', 'src', file); text = open(f, encoding='utf-8').read(); assert text.count(old) == 1, (file, old, text.count(old)); open(f, 'w', encoding='utf-8').write(text.replace(old, new))
    subprocess.run(['clang-cl', *flags, '-I' + d + '/runtime/include', '-c', f, '-Fo' + d + '/m.obj'], check=True)
    use = [x for x in objs if not ('services_tests' in x and os.path.basename(x) == file + '.obj')]; assert len(use) == len(objs) - 1
    open(d + '/link.rsp', 'w').write('\n'.join('"%s"' % x for x in use + [d + '/m.obj'] + vulkan))
    subprocess.run(['lld-link', '-nologo', '@' + d + '/link.rsp', 'winmm.lib', '-out:' + d + '/t.exe', '-subsystem:console', '-stack:16777216'], check=True)
    try: r = subprocess.run([d + '/t.exe', EBOOT, d + '/ud', test], capture_output=True, timeout=40, env=env).returncode
    except subprocess.TimeoutExpired: r = 'timeout'
    missed += r == 0; print('%2d %-9s %-15s %s' % (k, test, file, 'MISSED: ' + new if r == 0 else 'caught (%s)' % r), flush=True)
shutil.rmtree(os.path.join(B, 'mutant'), ignore_errors=True); print(f'{len(M) - missed} of {len(M)} caught'); sys.exit(missed != 0)
