"""progtime.py RUN FROM_S TO_S ..: a Deck run with jobs: each SPU program without what is nested in it, ms a frame, in stretches of the first view (seconds after its beginning)"""
import sys,json,collections,numpy as np; sys.path.insert(0,'tools'); import k2xjobs as J
K=J.KIND; n=sys.argv[1]; names,E=J.load('../captures/deck/%s.waits'%n); names=list(names); j=json.load(open('../captures/deck/%s.json'%n)); a0=j['stretches'][0]['from']; t=E['t0'].astype('i8'); print('recorded from second %.0f to %.0f of the view'%((t.min()-a0)/1e9,(t.max()-a0)/1e9)); T={}
P=list(zip(sys.argv[2::2],sys.argv[3::2])); order=collections.Counter()
for q,w in P:
    a,b=a0+float(q)*1e9,a0+float(w)*1e9; e=E[(t>=a)&(t<b)]; F=max(int((e['kind']==K['FLIP']).sum()),1); x=e[np.isin(e['kind'],(K['JOB'],K['MODULE'],K['SPU_SLEEP'],K['SPU_SPIN'],K['WORKER_SLEEP'],K['WORKER_LOCK']))]; ex=collections.Counter(); c=collections.Counter()
    for th in np.unique(x['thread']):
        y=x[x['thread']==th]; y=y[np.lexsort((-y['t1'].astype('i8'),y['t0']))]; st=[]
        for t0,t1,kd,nm in zip(y['t0'].astype('i8').tolist(),y['t1'].astype('i8').tolist(),y['kind'].tolist(),y['name'].tolist()):
            while st and st[-1][0]<=t0: st.pop()
            k=names[nm] if kd==K['JOB'] else 'job managers' if kd==K['MODULE'] else 'rest'; ex[k]+=t1-t0; c[k]+=1
            if st: ex[st[-1][1]]-=t1-t0
            st.append((t1,k))
    T[q]={k:(v/F/1e6,c[k]/F) for k,v in ex.items() if k!='rest'}; order.update({k:v[0] for k,v in T[q].items()}); print('%s to %s s: %d frames, all %.1f ms a frame'%(q,w,F,sum(v[0] for v in T[q].values())))
for k,_ in order.most_common(26): print('%-16s'%k[:16],'  '.join('%5.2f (%4.0f)'%T[q].get(k,(0,0)) for q,_ in P))
