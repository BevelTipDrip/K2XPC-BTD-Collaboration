"""who.py RUN FROM TO [STEP_US]: what each worker thread does, slice by slice: a letter for a program, lower case while it sleeps or spins in it, . nothing of the recorder's"""
import sys,json,numpy as np; sys.path.insert(0,'tools'); import k2xjobs as J
K=J.KIND; n=sys.argv[1]; names,E=J.load('../captures/deck/%s.waits'%n); names=list(names); j=json.load(open('../captures/deck/%s.json'%n)); t0=j['stretches'][0]['from']; a=(E['t0'].astype('i8')-t0)/1e6; b=(E['t1'].astype('i8')-t0)/1e6; s,e=float(sys.argv[2])*1e3,float(sys.argv[3])*1e3; q=float(sys.argv[4])/1e3 if len(sys.argv)>4 else .25
L={'elf00':'S','elf01':'C','elf04':'R','elf13':'V','elf13 helped':'V','elf13 own share':'V','wws02':'P','wws04':'Y','wws24':'A','elf08':'G','elf07':'G','elf06':'G','elf09':'L','elf11':'L','wws03':'F','wws23':'K'}
m=(b>s)&(a<e)&np.isin(E['kind'],[K[x] for x in ('JOB','MODULE','SPU_SLEEP','SPU_SPIN','WORKER_SLEEP')]); R=E[m]; A=a[m]; B=b[m]; N=int((e-s)/q)
print('S solver (elf00), C collisions (elf01), R (elf04), V visibility, P particles, Y rays, A animation, G L draw lists, m job manager; lower case: asleep or spinning inside; _ the worker sleeps. One sign is %.2f ms'%q)
for th in sorted(set(R['thread'].tolist())):
    g=['.']*N; w=np.flatnonzero(R['thread']==th); w=w[np.argsort(A[w]-B[w])]
    for i in w:
        k=R['kind'][i]; x,y=max(0,int((A[i]-s)/q)),min(N,int((B[i]-s)/q)+1)
        for z in range(x,y):
            if k==K['JOB']: g[z]=L.get(names[R['name'][i]],'O')
            elif k==K['MODULE']: g[z]='m'
            elif k==K['WORKER_SLEEP']: g[z]='_'
            elif k in (K['SPU_SLEEP'],K['SPU_SPIN']): g[z]=g[z].lower()
    print('%4d %s'%(th%1000,''.join(g)))
mw=(E['kind']==K['MAIN_WAIT'])&(b>s)&(a<e); g=['.']*N
for x,y in zip(a[mw],b[mw]):
    for z in range(max(0,int((x-s)/q)),min(N,int((y-s)/q)+1)): g[z]='w'
print('main %s'%''.join(g))
