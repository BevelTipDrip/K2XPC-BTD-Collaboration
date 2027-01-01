"""oldway.py RUN FROM TO: whose visits cost the job managers' own time (MODULE without the jobs in it), ms a frame, and what each program itself takes"""
import sys,json,collections,numpy as np; sys.path.insert(0,'tools'); import k2xjobs as J
K=J.KIND; n,q,w=sys.argv[1],float(sys.argv[2]),float(sys.argv[3]); names,E=J.load('../captures/deck/%s.waits'%n); names=list(names); j=json.load(open('../captures/deck/%s.json'%n)); a0=j['stretches'][0]['from']; t=E['t0'].astype('i8')
e=E[(t>=a0+q*1e9)&(t<a0+w*1e9)]; F=int((e['kind']==K['FLIP']).sum()); x=e[np.isin(e['kind'],(K['JOB'],K['MODULE'],K['SPU_SLEEP'],K['SPU_SPIN'],K['WORKER_SLEEP'],K['WORKER_LOCK']))]
OLD=('elf19','elf20','elf21','elf22','wws22','wws27'); own=collections.Counter(); cnt=collections.Counter(); jobs=collections.Counter(); prog=collections.Counter(); pc=collections.Counter(); task=collections.Counter(); tc=collections.Counter(); inmod=collections.Counter(); per=collections.Counter()
for th in np.unique(x['thread']):
    y=x[x['thread']==th]; y=y[np.lexsort((-y['t1'].astype('i8'),y['t0']))]; st=[]
    def close(s):
        kd,t0,t1,nest,kids,nm=s[:6]
        if kd==K['MODULE']:
            ks=set(kids); c='empty visit (no job)' if not kids else 'only native jobs' if not ks&set(OLD) else 'only old-way jobs' if ks<=set(OLD) else 'mixed'
            own[c]+=t1-t0-nest; cnt[c]+=1; jobs[c]+=len(kids)
            if ks&set(OLD): per['+'.join(sorted(k for k in ks if k in OLD))]+=t1-t0-nest
        elif kd==K['JOB']:
            inside=s[6]; (prog if inside else task)[nm]+=t1-t0-nest; (pc if inside else tc)[nm]+=1
    for t0,t1,kd,nm in zip(y['t0'].astype('i8').tolist(),y['t1'].astype('i8').tolist(),y['kind'].tolist(),y['name'].tolist()):
        while st and st[-1][2]<=t0: close(st.pop())
        N=names[nm] if kd==K['JOB'] else ''; mod=next((s for s in reversed(st) if s[0]==K['MODULE']),None)
        if st: st[-1][3]+=t1-t0
        if kd==K['JOB'] and mod and not any(s[0]==K['JOB'] for s in st): mod[4].append(N)
        st.append([kd,t0,t1,0,[],N,mod is not None])
    while st: close(st.pop())
ms=lambda v:v/F/1e6
print('%s, seconds %g to %g: %d frames'%(n,q,w,F)); print("manager's own time by kind of visit: ms a frame, visits a frame, jobs a frame")
for k,v in own.most_common(): print('  %-22s %5.2f  %6.1f  %6.1f  = %.1f us a visit'%(k,ms(v),cnt[k]/F,jobs[k]/F,v/cnt[k]/1e3))
print('  visits with old-way jobs, by program:',', '.join('%s %.2f'%(k,ms(v)) for k,v in per.most_common(8)))
print('jobs through the list: ms a frame (runs)'); print('  '+' | '.join('%s%s %.2f (%.1f)'%('*' if k in OLD else '',k,ms(v),pc[k]/F) for k,v in prog.most_common(20)))
print('not through the list (tasks): '+' | '.join('%s %.2f (%.1f)'%(k,ms(v),tc[k]/F) for k,v in task.most_common(20)))
