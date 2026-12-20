import re,sys,collections,numpy as np
P={'wws%02d'%k for k in range(6,23)};ev=[]
for l in open(sys.argv[1],errors='replace'):
    m=re.match(r'\s*([\d.]+) ms\s+\(\+\s*-?[\d.]+\) (.{14}) (\w+) (\w+)',l)
    if m:ev.append((float(m[1]),m[2].strip(),int(m[3],16),int(m[4],16)))
sig=None;S=[];G=collections.defaultdict(list);busy=[];idle=[]
jobs=[]
def flush():
    if not jobs or sig is None:return
    J=sorted(jobs);end=max(j[1] for j in J);t=sig;tot=end-sig
    # number of post jobs running over time
    e=sorted([(a,1) for a,b,_ in J]+[(b,-1) for a,b,_ in J]);c=0;last=sig;h=collections.Counter()
    for x,d in e:
        h[c]+=x-last;last=x;c+=d
    S.append([tot]+[h[k] for k in range(7)]);
    for a,b,n in J:G[n].append(b-a)
for t,w,a,b in ev:
    if w=='user signal':flush();sig=t;jobs=[]
    elif w in P:jobs.append((t-b/1e6,t,w))
S=np.array(S);print('signal -> last post job: mean %.2f ms; time with 0..6 post jobs running:'%S[:,0].mean(),S[:,1:].mean(0).round(2))
