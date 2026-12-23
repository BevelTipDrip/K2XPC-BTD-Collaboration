"""How far ahead of the queue thread (and so the card) the engine's main thread is, and whether that hides the 15 Hz logic ticks.

    py -3.14 kb/tools/k2xahead.py <name of the run> <label>:<from s>:<to s> ...      (in kb; a KZ_WAITS file in ../captures/waits)

Prints per stretch: in which shown frame a tick is seen as a long one, or that it is not seen; how long before the next flip the
main thread begins its next frame; how often the queue waits for commands that a job of the main thread's own frame is still
writing. Seconds count from the first flip. A tick is known by the main thread's wait at 4FBEB8. Written 2026-12-23
(gpu-half-busy-uneven-frames). Needs numpy.
"""
import sys,os,glob,collections,numpy as np; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode=True
import k2xjobs as K; k=K.KIND; P=np.percentile
def go(tag,parts):
    names,e=K.load(sorted(glob.glob('../captures/waits/%s-*.waits'%tag))[-1]); e=e[np.isin(e['kind'],[1,k['MAIN_WAIT'],k['QUEUE_JOB'],k['JOB']])]; e=e[np.argsort(e['t0'],kind='stable')]; fl=e[e['kind']==1]; ft=fl['t0'].astype(np.int64); t0=int(ft[0]); L=np.diff(ft)/1e6
    M=e[e['kind']==k['MAIN_WAIT']]; main=collections.Counter(M['thread'].tolist()).most_common(1)[0][0]; M=M[M['thread']==main]; tk=M[M['a']==0x4FBEB8]['t0'].astype(np.int64); tk=tk[np.r_[True,np.diff(tk)>30000000]]
    draw=[i for i,n in enumerate(names) if n in('elf13','elf06','elf07','elf08','elf09','elf11')]; J=e[(e['kind']==k['JOB'])&np.isin(e['name'],draw)]; js=J['t0'].astype(np.int64); je=J['t1'].astype(np.int64); Q=e[(e['kind']==k['QUEUE_JOB'])&((e['t1']-e['t0'])>300000)]; we=np.sort(M[M['a']==0x627CC]['t1'].astype(np.int64)); we=we[np.r_[np.diff(we)>1500000,True]]
    for lab,a,b in parts:
        A,B=int(t0+a*1e9),int(t0+b*1e9); r=np.where((ft[1:]>=A)&(ft[1:]<B))[0]; md=np.median(L[r]); T=tk[(tk>=A)&(tk<B)]; c=collections.Counter()
        for x in T:
            i=np.searchsorted(ft,x)-1; v=L[i:i+4]-md; j=int(np.argmax(v)); c[j if v[j]>0.7 else 'not seen']+=1
        print('## %s, %s: frame p50 %.2f ms; %d ticks: long frame is the one shown next %d, the one after %d, later %d; not seen %d'%(tag,lab,md,len(T),c[0],c[1],c[2]+c[3],c['not seen']))
        z=we[(we>=A)&(we<B)]
        if len(z)>20: d=(ft[np.minimum(np.searchsorted(ft,z),len(ft)-1)]-z)/1e6; print('      jobs done, main begins its next frame, before the next flip: p10 %.2f p50 %.2f p90 %.2f ms (%d times)'%(*P(d,(10,50,90)),len(z)))
        q=Q[(Q['t1']>=A)&(Q['t1']<B)]; q1=q['t1'].astype(np.int64); lag=[]; n=0
        for x in q1:
            u,v=np.searchsorted(js,[x-9000000,x]); h=np.where(je[u:v]>=x-20000)[0]
            if len(h):
                s=int(js[u+h[0]]); y=np.searchsorted(we,s)-1; n+=1
                if y>=0: lag.append((x-int(we[y]))/1e6)
        if n: print('      the queue waits for commands that a draw-list job of the frame main is in still writes: %d of %d waits over 0.3 ms with jobs recorded; %.2f ms (p50) after main began that frame'%(n,len(q1),np.median(lag)))
go(sys.argv[1],[(x.split(':')[0],float(x.split(':')[1]),float(x.split(':')[2])) for x in sys.argv[2:]])
