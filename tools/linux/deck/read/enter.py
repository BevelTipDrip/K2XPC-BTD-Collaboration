import struct,sys,numpy as np,collections
sys.dont_write_bytecode=True; sys.path.insert(0,'tools'); import k2xjobs as J
T=J.T;K=J.KIND;f,a,b=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]);h=open(f,'rb');h.read(8);_,nn=struct.unpack('<II',h.read(8));h.read(8);names=[]
for _ in range(nn): k,=struct.unpack('<I',h.read(4));names.append(h.read(k).decode('utf-8','replace'))
e=np.memmap(f,T,'r',offset=h.tell());fr=np.array(e['frame']);e=np.array(e[(fr>=a)&(fr<b)])
n=len(np.unique(e['frame'][e['kind']==25]));own={i for i,x in enumerate(names) if x.startswith('elf13 ')}
G=collections.defaultdict(list);L=collections.defaultdict(list)
for th in np.unique(e['thread'][e['kind']==26]):
    q=e[(e['thread']==th)];m=q[q['kind']==26];m=m[np.argsort(m['t0'])];j=q[(q['kind']==25)&~np.isin(q['name'],list(own))];j=j[np.argsort(j['t0'])];s=j['t0'].astype('i8');x=np.searchsorted(s,m['t0']);
    for k,o in zip(x,m):
        if k<len(j) and s[k]<int(o['t1']): G[names[j['name'][k]]].append(int(s[k])-int(o['t0']))
        y=np.searchsorted(s,o['t1'])-1
        if y>=0 and s[y]>=int(o['t0']): L[names[j['name'][y]]].append(int(o['t1'])-int(j['t1'][y]))
print('before the first job of a module, us median / mean, ms a frame; after the last')
for k,g in sorted(G.items(),key=lambda q:-sum(q[1])): g=np.array(g)/1e3;l=np.array(L.get(k,[0]))/1e3;print('%-8s %6.1f a frame  %6.1f %6.1f  %6.3f   after %5.1f %6.3f'%(k,len(g)/n,np.median(g),g.mean(),g.sum()/n/1e3,np.median(l),l.sum()/n/1e3))
