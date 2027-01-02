"""lines.py NAME BINARY THREAD [FUNCTION ..] [-n HOW_MANY]: what the port's own threads spend their time on, by source line: samples of perfgpu.sh (NAME.perf.gz) put on the very build that ran, with its names (built again from the
same commit it is the same byte for byte: compare it with the one in the AppImage first).  From kb/. Made 2027-01-01. A line of inlined code is given with the line of the function it stands in."""
import collections, glob, gzip, os, re, subprocess, sys
a = sys.argv[1:]; most = int(a.pop(a.index('-n') + 1)) if '-n' in a else 20; a = [x for x in a if x != '-n']; n, exe, t = a[:3]; want = a[3:]
L = re.compile(r'^\s*(.+?)\s+(\d+)\s+(?:[\d.]+:\s+)?([0-9a-f]+)\s+(.*?)\s+\((\S*?)\)\s*$'); C = collections.Counter(); N = 0; F = {}
for l in gzip.open('../captures/deck/%s.perf.gz' % n, 'rt', errors='replace'):
    m = L.match(l)
    if not m or m[1] != t: continue
    N += 1
    if m[5].endswith('/K2XPC') and (not want or m[4].split('(')[0] in want): C[int(m[3], 16)] += 1; F[int(m[3], 16)] = re.sub(r'\(.*', '', m[4])
s = sum(C.values()); ask = '\n'.join('0x%x' % x for x in C)
tool = next(iter(glob.glob(os.path.expandvars(r'%ProgramFiles(x86)%\Microsoft Visual Studio\2022\*\VC\Tools\Llvm\bin\llvm-symbolizer.exe'))), 'llvm-symbolizer')      # (binutils' addr2line cannot read clang's line tables)
r = subprocess.run([tool, '--output-style=GNU', '-e', exe, '-i', '-f', '-C', '-a'], input=ask, capture_output=True, text=True).stdout.replace('\\', '/').split('\n')
at = None; where = {}
for i, l in enumerate(r):
    if l.startswith('0x'): at = int(l, 16); where[at] = []
    elif at is not None and re.search(r':(\d+|\?)', l) and '/' in l or l.startswith('??'): where[at].append(re.sub(r' \(disc.*', '', l.split('/')[-1]))
by = collections.Counter(); out = collections.Counter()
for x, v in C.items():
    w = [y for y in where.get(x, []) if re.match(r'\S+\.(cpp|h|inc):\d+', y)] or ['?']; own = next((y for y in w if not re.match(r'(new_allocator|atomic|stl_|basic_|std_|alloc_|shared_ptr|invoke|unordered|hashtable|bits|xmmintrin|emmintrin|avx)', y)), w[0]); by[(F[x], own, w[-1] if w[-1] != own else '')] += v
print('%s, %s: %d samples of the thread, %d here' % (n, t, N, s))
for (f, o, u), v in by.most_common(most): print('  %5.1f %% of the thread  %-24s %-26s %s' % (100 * v / N, f[:24], o, ('in ' + u) if u else ''))
