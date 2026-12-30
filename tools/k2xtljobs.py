# tljobs.py RUN: from a timeline (KZ_TIMELINE): when things begin, in ms after the beat before, by name
import re,sys,numpy as np,collections
L=open('../captures/auto/%s.log'%sys.argv[1],encoding='utf-8',errors='replace').read(); E=[(float(m[1]),m[2].strip(),m[3],m[4]) for m in re.finditer(r'timeline +([\d.]+) ms +\(\+ *[\d.]+\) (\S.*?) +([0-9A-F]{8}) ([0-9A-F]{8})',L)]
B=np.array([t for t,w,_,_ in E if w=='lets a frame go']); P=np.median(np.diff(B)); by=collections.defaultdict(list)
for t,w,a,b in E:
    i=np.searchsorted(B,t)-1
    if 0<=i<len(B)-1: by[w if not w.startswith('main') else w+' '+a].append((i,t-B[i]))
print('beats',len(B),'step %.2f'%P)
rows=[]
for w,l in by.items():
    f=collections.defaultdict(list)
    for i,x in l: f[i].append(x)
    if len(f)<len(B)*.12: continue
    rows.append((np.median([min(x) for x in f.values()]),np.median([max(x) for x in f.values()]),w,len(f),len(l)/len(f)))
for a,b,w,n,c in sorted(rows): print('   %-26s first %6.2f, last %6.2f   in %3d of %d beats, %.1f times each'%(w,a,b,n,len(B)-1,c))
