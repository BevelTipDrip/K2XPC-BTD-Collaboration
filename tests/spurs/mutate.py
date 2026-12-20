"""Checks that the SPURS tests notice mistakes: builds the runtime with one deliberate error at a time and expects a failure.
usage: mutate.py [build dir]   (after tests/spurs/run.sh, in the same environment)"""
import glob, os, shutil, subprocess, sys

root = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
B = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, 'build', 'spurs'))
EBOOT = os.path.join(root, '..', 'Killzone 2  BCES00081', 'PS3_GAME', 'USRDIR', 'EBOOT.elf')
SRC, INC = 'runtime/src/', 'runtime/include/kz/'
# file, original text, replacement, test that must fail
M = [
    (INC + 'ppu_ops.h', 'if (!kz::res_lock_if(w, v)) return false;', 'v = kz::res_lock(w);', 'rules'),              # A-B-A unnoticed
    (SRC + 'spu.cpp', 'if (!same128(p, old)) return false;', '', 'rules'),                                           # plain stores unnoticed
    (SRC + 'spu.cpp', 'store_quad(p + i, o + i, n + i);', 'for (int k = 0; k < 2; k++) std::atomic_ref<u64>(p[i + k]).store(n[i + k]);', 'handover'), # record entries appear one after the other
    (SRC + 'spu.cpp', 'if (c != o) r = n == o ?', 'if (false) r = n == o ?', 'atomics'),                             # plain stores next to a PUTLLC lost
    (INC + 'reservation.h', 'return false;\n    v = cur', 'break;\n    v = cur', 'atomics'),                         # conditional stores ignore each other
    (SRC + 'spu.cpp', 'm.lsa = (m.lsa + n + 15) & ~15u;', 'm.lsa += n;', 'dma'),
    (SRC + 'spu.cpp', 'if (wait) { t.held.push_back(m); return; }', '', 'dma'),                                      # barrier overtakes a stalled list
    (INC + 'reservation.h', 'if (v & kResWaiters) [[unlikely]] res_wake(w);', '', 'lockline'),                       # sleepers are not woken
    (SRC + 'spurs_sync.cpp', 'signal_task((u32)ld64(P(q + Q_ADDR)), wake[i] & 0xFF);', ';', 'inflate'),
    (SRC + 'spurs.cpp', 'again = true; return true;', 'return true;', 'inflate'),                                    # signal that comes before the wait is lost
    (SRC + 'spurs_sync.cpp', 'woken != registered', 'false', 'inflate'),
    (SRC + 'spu.cpp', 't.ev_status |= SPU_EV_STALL; set_pending(t);', 't.ev_status |= SPU_EV_STALL;', 'jobs'),      # job manager gets no interrupts
    (SRC + 'spurs.cpp', 'if (v) kick(*in, in->nspus); RET(OK);', 'RET(OK);', 'jobs'),
    (SRC + 'spurs.cpp', 'st8(P(o + 32), (u8)w.cont);', 'st8(P(o + 32), 0);', 'jobs'),                                # "all done" reported too early
]
flags = ('-nologo -TP -EHsc -O2 -DNDEBUG -std:c++20 -MT -march=x86-64-v3 -clang:-ffp-contract=off -fno-strict-aliasing -W0 -D_CRT_SECURE_NO_WARNINGS').split()
objs = glob.glob(B + '/CMakeFiles/spurs_tests.dir/**/*.obj', recursive=True) + glob.glob(B + '/CMakeFiles/kz_ppu.dir/**/*.obj', recursive=True) + glob.glob(B + '/**/kz_spu.lib', recursive=True)
missed = 0
for k, (file, old, new, test) in enumerate(M):
    d = os.path.join(B, 'mutant'); shutil.rmtree(d, ignore_errors=True)
    shutil.copytree(root + '/runtime', d + '/runtime'); os.makedirs(d + '/tests/spurs'); shutil.copy(root + '/tests/spurs/test.cpp', d + '/tests/spurs')
    text = open(os.path.join(d, file)).read(); assert text.count(old) == 1, (file, old, text.count(old))
    open(os.path.join(d, file), 'w').write(text.replace(old, new))
    cpp = [file] if file.endswith('.cpp') else [SRC + 'spu.cpp', SRC + 'spurs.cpp', SRC + 'spurs_sync.cpp', 'tests/spurs/test.cpp']
    use, out = list(objs), []
    for c in cpp:
        o = os.path.join(d, os.path.basename(c) + '.obj'); out.append(o)
        subprocess.run(['clang-cl', *flags, '-I' + d + '/runtime/include', '-c', os.path.join(d, c), '-Fo' + o], check=True)
        use = [x for x in use if os.path.basename(x) != os.path.basename(c) + '.obj' or 'spurs_tests' not in x]
    open(d + '/link.rsp', 'w').write('\n'.join('"%s"' % x for x in use + out))
    subprocess.run(['lld-link', '-nologo', '@' + d + '/link.rsp', 'winmm.lib', '-out:' + d + '/t.exe', '-subsystem:console', '-stack:16777216'], check=True)
    try: r = subprocess.run([d + '/t.exe', EBOOT, B + '/inflate.bin', test], capture_output=True, timeout=40).returncode
    except subprocess.TimeoutExpired: r = 'timeout'
    missed += r == 0; print('%2d %-8s %-22s %s' % (k, test, os.path.basename(file), 'MISSED: ' + new if r == 0 else 'caught (%s)' % r), flush=True)
print(f'{len(M) - missed} of {len(M)} caught'); sys.exit(missed != 0)
