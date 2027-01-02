"""threads.py NAME [THREAD ..] [-n HOW_MANY]: what the port's own threads spend their processor time on, by function and by library: from perfall.sh or perftime.sh (NAME.perf.gz).  From kb/. Made 2027-01-01."""
import collections, gzip, re, sys
a = sys.argv[1:]; most = int(a.pop(a.index('-n') + 1)) if '-n' in a else 24; a = [x for x in a if x != '-n']; n = a[0]; want = a[1:] or ['gpu queue', 'gpu reader', 'gpu recorder', 'gpu presenter']
L = re.compile(r'^\s*(.+?)\s+(\d+)\s+(?:[\d.]+:\s+)?([0-9a-f]+)\s+(.*?)\s+\((\S*?)\)\s*$'); F = collections.defaultdict(collections.Counter); D = collections.defaultdict(collections.Counter); N = collections.Counter(); every = 0
for l in gzip.open('../captures/deck/%s.perf.gz' % n, 'rt', errors='replace'):
    m = L.match(l)
    if not m: continue
    every += 1; t = m[1]; N[t] += 1; so = m[5].split('/')[-1] or 'kernel'; f = m[4].replace('(anonymous namespace)::', ''); f = re.sub(r'^(?:void|bool|int|unsigned int|unsigned long|float|auto|static) ', '', f); f = re.sub(r'\((?!anon).*', '', re.sub(r'<(?:[^<>]|<[^<>]*>)*>', '', f)).strip() or m[4][:50]
    if f == '[unknown]': f = ('kernel' if m[3].startswith('ffff') else so) + ' (no name)'
    F[t][(f, so)] += 1; D[t][so] += 1
print('%s: %d samples;' % (n, every), ', '.join('%s %.1f %%' % (t, 100 * v / every) for t, v in N.most_common(12)))
for t in want:
    if not N[t]: continue
    s = N[t]; print('\n%s: %.1f %% of all | %s' % (t, 100 * s / every, ', '.join('%s %.0f %%' % (d, 100 * v / s) for d, v in D[t].most_common(5)))); run = 0
    for (f, so), v in F[t].most_common(most): run += v; print('   %5.1f %%  %-60s %s' % (100 * v / s, f[:60], '' if so == 'K2XPC' else so))
    print('   together %.0f %%' % (100 * run / s))
