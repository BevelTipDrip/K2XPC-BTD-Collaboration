"""Each big spike that reached the handover in a session played by hand: its steps, the chip, and what the log says within 0.4 s.  py -3.14 bigones.py FILE (without .pace) FROM TO [ms]"""
import re,sys,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); f,A,B=sys.argv[1],float(sys.argv[2]),float(sys.argv[3]); LIM=float(sys.argv[4]) if len(sys.argv)>4 else 24
raw=open(f+'.pace','rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); k1=r[r['kind']==1]; k1=k1[np.argsort(k1['frame'],kind='stable')]; p=k1['v'].astype(np.int64); F=p[:,0]/1e6; C=p[:,3]/1e6; w=C-F; t0=F[0]; g=np.sort(r['v'][r['kind']==3][:,0].astype(np.int64))/1e6; g=g[np.r_[True,np.diff(g)>4]]; q=r[r['kind']==6]['v'].astype(np.int64); k5=r[r['kind']==5]['v'].astype(np.int64)
lines=[]
for l in open(f+'.log','rb'):
    m=re.match(rb'\s*(\d+) \[(\d+)\] (.*)',l)
    if m: lines.append((int(m[1]),m[3].decode('utf-8','replace').strip()))
# the log's clock against the recording's: the same change of a setting in both
s=[t for t,x in lines if x.startswith('port settings: msaa set')][0]; n=[x[0]/1e6 for x in k5 if x[1]==1][1]; off=n-s
dF=np.r_[0,np.diff(F)]; dC=np.r_[0,np.diff(C)]; last=-99; c=0
for k in np.where(((dC>LIM))&(F-t0>A*1e3)&(F-t0<B*1e3))[0]:
    if k-last<8: continue
    last=k; a=max(1,k-3); b=min(len(F),k+4); i=np.searchsorted(g,F[a:b]-2)-1; st=np.diff(np.r_[g[i[0]-1],g[i]]); u=q[(q[:,0]/1e6>C[k]-260)&(q[:,0]/1e6<C[k]+60)]; near=[x[:90] for t,x in lines if -400<t+off-C[k]<150 and not x.startswith(('audio port','gpu: us per','gpu: the end','KZ_','gpu: textures','gpu: last','particles:'))]
    v=lambda x:' '.join('%3.0f'%y for y in x); c+=1
    print('%7.2f | flip %s | start to flip %s | to call %s | call %s | chip %s MHz %s W | %s'%((C[k]-t0)/1e3,v(dF[a:b]),v(F[a:b]-g[i]),v(w[a:b]),v(dC[a:b]),'/'.join('%d'%x for x in u[:,1]),'/'.join('%.0f'%(x/1e3) for x in u[:,3]),' ; '.join(near)[:200]))
print(c,'spikes')
