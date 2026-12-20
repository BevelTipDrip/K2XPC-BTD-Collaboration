# pace.py RUN: where the engine's flips land against the monitor's refreshes (KZ_PRESENT_LOG with KZ_DISPLAY_SYNC=1)
import re,sys,bisect,collections,statistics as st
f=0;R=[];F=[]
for l in open('build/runs/%s/log.txt'%sys.argv[1],errors='replace'):
    m=re.search(r'\] (refresh|lat flip) (\d+)',l)
    if m: (R if m[1]=='refresh' else F).append(int(m[2]))
q=10_000_000  # QueryPerformanceFrequency on this machine: 10 MHz
F=F[len(F)//3:]  # gameplay part
iv=[(b-a)/q*1000 for a,b in zip(F,F[1:])]
print('%s: %d flips, interval median %.2f ms, stdev %.2f ms'%(sys.argv[1],len(iv),st.median(iv),st.pstdev(iv)))
if R:
    k=[bisect.bisect_right(R,x) for x in F if R[0]<x<R[-1]]
    h=collections.Counter(b-a for a,b in zip(k,k[1:]))
    print('  refreshes between flips:',', '.join('%d: %.1f%%'%(n,100*c/sum(h.values())) for n,c in sorted(h.items())))
