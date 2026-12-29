"""How even the frames come: where they are handed over, and on the screen; the author's build (1.1.5 and later, its own KZ_PACE_LOG) and ours alike.  py -3.14 kb/tools/k2xeven.py RUN [RUN ..]
Runs of k2xauto.py with K2X_REFRESH=1 and KZ_PACE_LOG=<captures>/auto/RUN.pace, WITHOUT KZ_LATENCY or KZ_PRESENT_LOG: their lines in the log disturb the author's presenting thread. Written 2026-12-29 (input-latency, even-pace)."""
import sys,json,os,numpy as np
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode=True; import k2xlatency as K
print('run      view    calls: within 5 %, 1 % / 0.1 % low | on the screen: within 5 %, 1 % / 0.1 % low, longest ms, over 1.5 periods')
for n in sys.argv[1:]:
    at=lambda x: os.path.join(K.AUTO,n+x); ev=np.load(at('.refresh.npy')).astype(np.int64)/1e6; raw=open(at('.pace'),'rb').read()
    if len(raw)%48==0 and np.frombuffer(raw[:48*50],K.ROW)['kind'].max()<9: r=np.frombuffer(raw,K.ROW); c=np.sort(r[r['kind']==1]['v'][:,3].astype(np.int64))/1e6
    else: d=np.frombuffer(raw[:len(raw)//24*24],'<u8').reshape(-1,3); w=(d[:,0]>>32).astype(int); c=np.sort(d[w==9][:,1].astype(np.int64))/1e6
    for z in json.load(open(at('.json')))['stretches']:
        a,b=z['from']/1e6+300,z['to']/1e6; x=c[(c>a)&(c<b)]; e=K.own(x,ev,K.gap(ev,x)); s=np.unique(e[np.isfinite(e)]); dc,ds=np.diff(x),np.diff(s); f=lambda q:100*(np.abs(q/np.median(q)-1)<.05).mean(); L=lambda q,p:1000/np.percentile(q,p)
        print('%-8s %-6s %3.0f %%, %3.0f / %3.0f | %3.0f %%, %3.0f / %3.0f, %.1f, %.2f %%'%(n,z['view'],f(dc),L(dc,99),L(dc,99.9),f(ds),L(ds,99),L(ds,99.9),ds.max(),100*(ds>1.5*np.median(ds)).mean()))
