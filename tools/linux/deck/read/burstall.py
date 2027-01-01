"""burstall.py RUN: how many of the late pictures of a route have a heavy physics step shortly before them, against what chance would give"""
import sys,json,numpy as np; sys.path.insert(0,'tools'); import k2xjobs as J
K=J.KIND; n=sys.argv[1]; names,E=J.load('../captures/deck/%s.waits'%n); names=list(names); j=json.load(open('../captures/deck/%s.json'%n)); s=j['stretches'][0]; t0=s['from']; a=E['t0'].astype('i8'); b=E['t1'].astype('i8')
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); p=np.fromfile('../captures/deck/%s.pace'%n,ROW); c=np.sort(p['v'][p['kind']==1][:,3].astype('i8')); c=c[(c>t0)&(c<t0+46e9)]; d=np.diff(c)/1e6; late=c[1:][d>13]
m=(E['kind']==K['JOB'])&np.isin(E['name'],[names.index(x) for x in ('elf00','elf01','elf04') if x in names])&(a>t0)&(a<t0+46e9); x=a[m]; w=(b-a)[m]/1e6; o=np.argsort(x); x=x[o]; w=w[o]; cut=np.flatnonzero(np.diff(x)>8e6)+1; S=np.split(np.arange(len(x)),cut); st=np.array([x[i[0]] for i in S]); en=np.array([x[i[-1]]+w[i[-1]]*1e6 for i in S]); sm=np.array([w[i].sum() for i in S])
print(n,'physics steps: %d in 46 s, processor time of one: median %.1f, p90 %.1f, p99 %.1f, most %.1f ms'%(len(S),np.median(sm),*np.percentile(sm,[90,99]),sm.max()))
for lim in (15,25,40):
    h=sm>lim; near=lambda t: ((st[h]<t)&(en[h]+45e6>t)).any(); cover=np.mean([near(t) for t in np.linspace(t0+1e9,t0+45e9,4000)]); print('   steps over %d ms: %3d | late pictures (%d) with one in the 45 ms before: %3.0f %%, by chance %2.0f %%'%(lim,h.sum(),len(late),100*np.mean([near(t) for t in late]) if len(late) else 0,100*cover))
