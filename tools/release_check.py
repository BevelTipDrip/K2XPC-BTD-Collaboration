"""release_check.py OLD.zip NEW.zip [OLD.AppImage NEW.AppImage]: what somebody who updates gets, before a release goes out.
Lists the files that are gone, new or changed between two packages for Windows, and says whether the game code must be built again: its stamp covers every file in sdk/ and tools/,
the compiler and the linker (game_build.cpp, stamp_of). The release's text has to say the same. Exit 1: everybody must build again. Made 2027-01-02, when two names in sdk/include/kz/player.h would have done that unnoticed.
The AppImages are only listed by size: their sdk/ and tools/ come from the same checkout."""
import sys, zipfile
for s in (sys.stdout, sys.stderr): s.reconfigure(encoding='utf-8', errors='replace')
if len(sys.argv) < 3: sys.exit(__doc__)
old, new = ({i.filename.split('/', 1)[1]: i.CRC for i in zipfile.ZipFile(p).infolist() if not i.is_dir()} for p in sys.argv[1:3])
bad = zipfile.ZipFile(sys.argv[2]).testzip(); gone, more, other = sorted(set(old) - set(new)), sorted(set(new) - set(old)), sorted(k for k in old if k in new and old[k] != new[k])
print('%d files before, %d now%s' % (len(old), len(new), '; DAMAGED: ' + bad if bad else ''))
for what, l in (('gone', gone), ('new', more), ('changed', other)): print('%-8s %s' % (what, ', '.join(l) or '-'))
STAMP = lambda f: (f.startswith(('sdk/', 'tools/')) and '__pycache__' not in f and not f.endswith('.pyc')) or f.startswith('toolchain/')
again = [f for f in gone + more + other if STAMP(f)]
print('GAME CODE: everybody who updates must build it again, because of ' + ', '.join(again) if again else 'game code: what is built stays')
for p in sys.argv[3:]:
    import os; print('%s: %.1f MB' % (os.path.basename(p), os.path.getsize(p) / 1e6))
sys.exit(1 if again or bad else 0)
