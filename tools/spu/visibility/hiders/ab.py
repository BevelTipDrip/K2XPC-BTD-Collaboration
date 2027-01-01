# ab.py TAPE N EXE[:VAR=..,..] ..: by turns; the middle of N plays for each kind of run: us least / first
import subprocess, sys, re, statistics as st
S = '<scratch>'; T, n, X = sys.argv[1], int(sys.argv[2]), sys.argv[3:]; R = {}
kinds = {}
try:
    sys.path.insert(0, S); from look import jobs, args, Mem
    for q, j in enumerate(jobs(T)):
        a = args(j['c']); m = Mem(j['tape']); kinds[q] = 'sun' if m.w(a[0] + 0xE0) else 'picture' if m.w(a[0] + 0xF4) == 0x100 else 'lamps'
except Exception as e: print(e)
for i in range(n):
    for x in X if i % 2 == 0 else X[::-1]:
        exe, _, more = x.partition(':')
        o = subprocess.run([r'C:\Program Files\Git\bin\bash.exe', S + '/run.sh', exe, T, 'TAPE_TIMES=1'] + [e for e in more.split(',') if e], capture_output=True, text=True).stdout; k = 0
        for l in o.split('\n'):
            m = re.match(r'time (\d+) ([\d.]+) ([\d.]+)', l)
            if m: R.setdefault(x, {}).setdefault(int(m[1]), []).append((float(m[2]), float(m[3]))); k += 1
        if not k: print(o[:600]); sys.exit()
for x in X:
    d = R[x]; out = []
    for kd in ('picture', 'sun', 'lamps', 'all'):
        v = [q for q in d if kd == 'all' or kinds.get(q) == kd]
        if v: out.append('%s (%d) %.1f / %.1f' % (kd, len(v), sum(min(p[0] for p in d[q]) for q in v) / len(v), sum(st.median(p[1] for p in d[q]) for q in v) / len(v)))
    print('%-40s' % x, '; '.join(out))
