# chain.py LOG: the engine's own loop, averaged over the frames of a KZ_TIMELINE log, in ms from the moment the main thread has seen all tasks done (sub_62720)
import re,sys,numpy as np,collections
ev=[]
for l in open(sys.argv[1],errors='replace'):
    m=re.search(r'timeline\s*([\d.]+) ms\s+\(\+\s*-?[\d.]+\) (.{14}) (\w+) (\w+)',l)
    if m: ev.append((float(m[1]),m[2].strip(),int(m[3],16)&(0xffff if m[2][:3] in('wws','elf') else ~0),int(m[4],16)))
ev.sort(); red=[]
for t,w,x,y in ev:                                              # end of each wait for all tasks
    if w=='main call' and x&0xffffff==0x627cc: (red.__setitem__(-1,t) if red and t-red[-1]<1.6 else red.append(t))
R=collections.defaultdict(list)
for a,b in zip(red,red[1:]):
    if not 4<b-a<12: continue
    R['loop'].append((0,b-a)); seg=collections.defaultdict(list)
    for t,w,x,y in ev:
        if a-.2<t<=b+.05:
            s=t-y/1e6
            if w[:3]=='elf' and w<'elf18' and s>a-.05: seg[w].append((s-a,t-a))
            elif w in('wws23','wws04','wws01','wws05','wws02') and s>a-.05: seg[w].append((s-a,t-a))
            elif w=='main call' and x&0xffffff==0x48b18: seg['main waits for the GPU label'].append((t-a-y/1e6,t-a))
            elif w=='main call' and x&0xffffff==0x627cc: seg['main waits for all tasks'].append((t-a-y/1e6,t-a))
            elif w in('user signal','flip','job done','wait for job','late label') and (w!='late label' or x&0xfff==0x4b0): seg[w+(' %X'%(x&0xffff) if w in('job done','wait for job') and x&0xff==0xdc else '' if w not in('job done','wait for job') else ' end' )].append((t-a,t-a))
    for k,v in seg.items():
        if k=='elf13': # the long first one, then the short ones
            e=[p for p in v if p[0]<v[0][0]+3]; l=[p for p in v if p[0]>=v[0][0]+3]; R['elf13 first'].append((min(p[0] for p in e),max(p[1] for p in e))); v=l; k='elf13 last'
            if not v: continue
        R[re.sub(r' \w+60DC',' 60DC',k)].append((min(p[0] for p in v),max(p[1] for p in v)))
print('%d loops'%len(R['loop']))
for k,v in sorted(R.items(),key=lambda q:np.mean([p[0] for p in q[1]])): print('%-30s %5.2f .. %5.2f   (%3d frames)'%(k,np.mean([p[0] for p in v]),np.mean([p[1] for p in v]),len(v)))
