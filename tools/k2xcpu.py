"""On which processors the draw-list tasks lose their processor to something else.

    py -3.14 kb/tools/k2xcpu.py <run of k2xauto.py>          (from kb; the run needs KZ_WAITS_JOBS=1)

For each view: runs by the processor they began on, how many lost it for more than 0.1 ms, and the mean loss (wall time less cycles at 4.22 GHz,
this PC's clock). 2026-12-24: processor 0 takes the graphics interrupts, 95 % of elf08's runs there were held up, 0 to 2 % elsewhere.
Written 2026-12-24 (main-thread-waits). Needs numpy.
"""
import sys,json,collections,numpy as np; sys.path.insert(0,__import__('os').path.dirname(__import__('os').path.abspath(__file__))); sys.dont_write_bytecode=True
import k2xjobs as K
r=sys.argv[1]; j=json.load(open('../captures/auto/%s.json'%r)); n,E0=K.load('../captures/waits/auto-%s.waits'%r); k=K.KIND
for v,s in enumerate(j['stretches']):
    e=E0[(E0['t0']>=s['from'])&(E0['t0']<=s['to'])]; J=e[e['kind']==k['JOB']]; nm=np.array(n+[''])[np.minimum(J['name'],len(n))]
    for ps in (('elf08',),('elf13','elf07','elf06','elf09','elf11')):
        q=J[np.isin(nm,ps)]; d=(q['t1'].astype(np.int64)-q['t0'].astype(np.int64))/1e6; c=q['bytes'].astype(float); lost=np.clip(d-c/4.22e6,0,None); a=q['b']>>8; b=q['b']&255
        print(r,s['view'],'+'.join(ps),len(q),'runs; lost > 0.1 ms: %.1f %%'%(100*(lost>.1).mean())); 
        print('   begun on processor (share of runs, of these lost > 0.1 ms, mean loss ms):',' '.join('%d:%.0f%%/%.0f%%/%.2f'%(x,100*(a==x).mean(),100*(lost[a==x]>.1).mean(),lost[a==x].mean()) for x in range(16) if (a==x).sum()>10))
        w=lost>.1; print('   of the runs that lost it: begun on 10 or 11: %.0f %%, moved to another processor: %.0f %%; of the others moved: %.0f %%'%(100*np.isin(a[w],(10,11)).mean(),100*(a[w]!=b[w]).mean(),100*(a[~w]!=b[~w]).mean()))
