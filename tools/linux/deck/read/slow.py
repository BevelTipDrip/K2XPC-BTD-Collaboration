"""What the main thread does in the slow frames of a session played by hand (KZ_WAITS): py -3.14 slow.py FILE.waits [from s] [to s]
For each stretch of slow frames and for the calm frames before it: ms a frame that the main thread waits, by place; what it works itself; and the SPU jobs' ms a frame, by program."""
import os,struct,sys,numpy as np
f=sys.argv[1]; h=open(f,'rb'); assert h.read(8)==b'KZWAITS1'; size,names_n=struct.unpack('<II',h.read(8)); n,=struct.unpack('<Q',h.read(8)); names=[]
for _ in range(names_n): k,=struct.unpack('<I',h.read(4)); names.append(h.read(k).decode('utf-8','replace'))
at=h.tell(); T=np.dtype([('t0','<u8'),('t1','<u8'),('bytes','<u8'),('kind','<u4'),('a','<u4'),('b','<u4'),('name','<u4'),('thread','<u4'),('frame','<u4')]); e=np.fromfile(f,T,offset=at); e=e[e['kind']>0]
t0=e['t0'].astype(np.int64)/1e6; t1=e['t1'].astype(np.int64)/1e6; kind=e['kind']; N=lambda i: names[i] if i<len(names) else str(i)
fl=np.sort(t0[kind==1]); d=np.diff(fl); s0=fl[0]; A=float(sys.argv[2]) if len(sys.argv)>2 else 0; B=float(sys.argv[3]) if len(sys.argv)>3 else 1e9
K={22:'main waits in call',14:'main waits for a pixel count',20:'page on the card',25:'job',19:'waits for the card',16:'queue waits for a job',15:'queue has nothing'}
def union(a,b,lo,hi):
    o=np.argsort(a); a=np.maximum(a[o],lo); b=np.minimum(b[o],hi); m=b>a; a,b=a[m],b[m]
    if not len(a): return 0
    b=np.maximum.accumulate(b); st=np.r_[True,a[1:]>b[:-1]]; i=np.where(st)[0]; return (b[np.r_[i[1:]-1,len(b)-1]]-a[i]).sum()
def table(i,j,what):
    lo,hi=fl[i],fl[j]; fr=j-i; m=(t1>lo)&(t0<hi); out=[]
    mw=m&(kind==22); g={}
    for x in np.unique(e['a'][mw]): z=mw&(e['a']==x); g[x]=union(t0[z],t1[z],lo,hi)/fr
    tot=union(t0[mw],t1[mw],lo,hi)/fr; rep=m&(kind==14); tot2=union(t0[rep],t1[rep],lo,hi)/fr
    jb=m&(kind==25); js={}
    for x in np.unique(e['name'][jb]): z=jb&(e['name']==x); js[N(x)]=((np.minimum(t1[z],hi)-np.maximum(t0[z],lo)).sum()/fr,z.sum()/fr)
    print('%s %7.2f s: %3d frames of %4.1f ms | main thread waits %4.1f, works %4.1f | waits at %s | SPU jobs %.1f ms: %s'%(what,(lo-s0)/1e3,fr,(hi-lo)/fr,tot+tot2,(hi-lo)/fr-tot-tot2,', '.join('%X %.1f'%(x,v) for x,v in sorted(g.items(),key=lambda x:-x[1])[:6]),sum(v[0] for v in js.values()),', '.join('%s %.1f (%.0f)'%(x,*v) for x,v in sorted(js.items(),key=lambda x:-x[1][0])[:9])))
print('%d events, %d frames, %.0f s'%(len(e),len(fl),(fl[-1]-s0)/1e3)); i=0; done=0
while i<len(d):
    if d[i]>24 and A<(fl[i]-s0)/1e3<B:
        k=i; gap=0; last=i
        while k<len(d) and gap<5:
            if d[k]>24: last=k; gap=0
            else: gap+=1
            k+=1
        slow=(d[i:last+1]>24).sum()
        if slow>=3: table(max(0,i-70),max(1,i-6),'  calm'); table(i,last+1,'  SLOW'); done+=1
        i=last+1
    else: i+=1
    if done>8: break
