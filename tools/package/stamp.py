"""stamp.py ROOT [GAME_LINK_VERSION]: the stamps of runtime/src/game_build.cpp for the folder that holds sdk, tools and toolchain: as up to 1.1.7 (Python's scripts counted), and as now. For the pair in game_build_current that
spares players of the AppImage a new build of the game when only the scripts went."""
import hashlib, os, re, struct, sys
R = sys.argv[1]; H = open(os.path.join(os.path.dirname(__file__), '../../runtime/include/kz/game_link.h'), encoding='utf-8').read(); link = int(re.search(r'kGameLinkVersion\s*=\s*(\d+)', H)[1])
B = open(os.path.join(os.path.dirname(__file__), '../../runtime/src/game_build.cpp'), encoding='utf-8').read(); setup = int(re.search(r'kSetupVersion\s*=\s*(\d+)', B)[1])
seg = re.search(r'kGameRequired\{[^}]*"([0-9a-f]{64})"', open(os.path.join(os.path.dirname(__file__), '../../runtime/src/game_build.h'), encoding='utf-8').read())[1]
F = [os.path.relpath(os.path.join(d, x), R).replace('\\', '/') for t in ('sdk', 'tools') for d, _, f in os.walk(os.path.join(R, t)) for x in f]
F += [x for x in ('toolchain/llvm/bin/clang-cl.exe', 'toolchain/llvm/bin/lld-link.exe', 'toolchain/llvm/bin/clang', 'toolchain/llvm/bin/ld.lld') if os.path.exists(os.path.join(R, x))]; F.sort(key=lambda x: x.split('/'))
for name, old in (('up to 1.1.7', True), ('now', False)):
    h = hashlib.sha256(seg.encode() + struct.pack('<I', link) + (b'' if old else struct.pack('<i', setup)))
    for f in F:
        if old or not f.endswith(('.py', '.pyc')): h.update(f.encode()); h.update(open(os.path.join(R, f), 'rb').read())
    print(f'{name:12}', h.hexdigest())
