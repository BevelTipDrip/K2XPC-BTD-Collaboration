"""mainframe.py RUN FROM TO: the main thread frame by frame (from 50580 to 50580, in the part with recorded jobs): on a processor (MAIN_AT's ns), waiting by place, and the rest (the wait before the input is read, or another thread on its core).  From kb/. Made 2027-01-01."""
import sys,json,collections,numpy as np; sys.path.insert(0,'tools'); import k2xjobs as J
K=J.KIND; n,A,B=sys.argv[1],float(sys.argv[2]),float(sys.argv[3]); names,E=J.load('../captures/deck/%s.waits'%n); j=json.load(open('../captures/deck/%s.json'%n)); t0=j['stretches'][0]['from']; a=(E['t0'].astype('i8')-t0)/1e6; b=(E['t1'].astype('i8')-t0)/1e6; k=E['kind']
m=(k==K['MAIN_AT']); o=np.argsort(a[m]); mt,mc=a[m][o],E['bytes'][m][o].astype(float)/1e6
w=np.flatnonzero((k==K['MAIN_WAIT'])&(a>A*1e3)&(a<B*1e3)); w=w[np.argsort(a[w])]; W0,W1,WA=a[w],b[w],E['a'][w]; PACE=(0x47A68,0x48B18,0x53F334)
s=W0[WA==0x50580]; s=s[np.r_[True,np.diff(s)>3]]; R=[]; P=collections.defaultdict(list); C=collections.Counter()
for x,y in zip(s[:-1],s[1:]):
    if y-x>45: continue
    q=slice(*np.searchsorted(W0,(x,y))); d,pl=W1[q]-W0[q],WA[q]; i,jj=np.searchsorted(mt,(x,y))
    if jj-i<10: continue
    cpu=np.interp(y,mt,mc)-np.interp(x,mt,mc); pw=d[np.isin(pl,PACE)].sum(); R.append((x,y-x,d.sum(),pw,cpu))
    for z in set(pl.tolist()): P[z].append((d[pl==z].sum(),len(R)-1)); C[z]+=int((pl==z).sum())
R=np.array(R); F,W,PW,CPU=R[:,1],R[:,2],R[:,3],R[:,4]; need=CPU+W-PW; rest=F-W-CPU
q=lambda v:'mean %5.2f  middle %5.2f  95 %% %5.2f  99 %% %5.2f  longest %5.2f'%((v.mean(),)+tuple(np.percentile(v,(50,95,99,100))))
print('%s %g to %g s: %d frames'%(n,A,B,len(R)))
for t,v in (('frame',F),('on a processor',CPU),('waits for work',W-PW),('waits for the picture',PW),('rest',rest),('NEEDS: work + waits',need)): print('  %-22s'%t,q(v))
print('  needs over 11.1 ms: %.1f %% of the frames, over 12.5: %.1f %%'%(100*(need>11.1).mean(),100*(need>12.5).mean()))
slow=need>np.percentile(need,95); mid=(need>np.percentile(need,40))&(need<np.percentile(need,60)); print('  slowest 5 %% against the middle: on a processor %.2f / %.2f, waits for work %.2f / %.2f'%(CPU[slow].mean(),CPU[mid].mean(),(W-PW)[slow].mean(),(W-PW)[mid].mean()))
print('  waits by place, ms a frame (slowest 5 %, middle), times a frame')
for z,v in sorted(P.items(),key=lambda t:-sum(x for x,_ in t[1]))[:14]:
    u=np.zeros(len(R)); u[[i for _,i in v]]=[x for x,_ in v]; print('   %6X  %5.2f  (%.2f, %.2f)  %.1f'%(z,u.mean(),u[slow].mean(),u[mid].mean(),C[z]/len(R)))
np.save(sys.argv[4],R) if len(sys.argv)>4 else None
