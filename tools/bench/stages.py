import re,sys,numpy as np
ev=[]
for l in open(sys.argv[1],errors='replace'):
    m=re.search(r'timeline\s*([\d.]+) ms\s+\(\+\s*-?[\d.]+\) (.{14}) (\w+) (\w+)',l)
    if m:ev.append((float(m[1]),m[2].strip(),int(m[3],16),int(m[4],16)))
fr=[];cur=None
for t,w,a,b in ev:
    if w=='flip':
        if cur:fr.append(cur)
        cur=[(t,w,a,b)]
    elif cur:cur.append((t,w,a,b))
S={}
def add(k,v):S.setdefault(k,[]).append(v)
for f,g in zip(fr,fr[1:]):
    t0=f[0][0];add('1 frame',g[0][0]-t0);w0=None;tot=0;wj=0
    uc=[t for t,w,a,b in f if w=='user command'];us=[t for t,w,a,b in f if w=='user signal']
    if uc:add('2 flip -> user command',uc[0]-t0)
    if us:add('3 flip -> user signal',us[0]-t0)
    for t,w,a,b in f:
        if w=='wait for job':w0=t
        if w=='job done' and w0:wj+=t-w0;last=(w0,t);w0=None
        if w=='idle':i0=t
        if w=='commands':add('5 idle total part',t-i0 if 'i0' in dir() else 0)
        if w=='gpu batch':tot+=a/1000
    add('4 job wait total',wj);add('6 gpu busy',tot)
    if wj and us:add('7 last job wait from',last[0]-t0);add('8 last job done',last[1]-t0);add('9 signal -> last job done',last[1]-us[0]);add('a job done -> next flip',g[0][0]-last[1])
for k in sorted(S):v=np.array(S[k]);print('%-28s mean %6.2f  median %6.2f  95%% %6.2f'%(k,v.mean(),np.median(v),np.percentile(v,95)))
