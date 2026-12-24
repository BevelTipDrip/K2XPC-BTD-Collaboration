"""The chain that sets the frame time: main thread, then the engine's draw-list tasks (taskset tm_general) one after another.

    py -3.14 kb/tools/k2xchain.py <name of the run>:<from s>:<to s>:<label> ...      (in kb; needs a run with KZ_WAITS_JOBS=1)

One loop of the main thread goes from the end of one wait at 627CC to the end of the next. Prints when each task begins and ends in
it (medians), the gaps between them and the usual orders. Seconds count from the first flip. Written 2026-12-23
(gpu-half-busy-uneven-frames). Needs numpy.
"""
import sys,os,glob,collections,numpy as np; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode=True
import k2xjobs as K; k=K.KIND; P=np.percentile
def go(tag,a,b,lab):
    names,e=K.load(sorted(glob.glob('../captures/waits/%s-*.waits'%tag)+glob.glob('../captures/waits/%s.waits'%tag))[-1]); e=e[np.isin(e['kind'],[1,k['MAIN_WAIT'],k['JOB'],k['QUEUE_JOB'],k['READY']])]; e=e[np.argsort(e['t0'],kind='stable')]; fl=e[e['kind']==1]; ft=fl['t0'].astype(np.int64); t0=int(ft[0]); A,B=int(t0+a*1e9),int(t0+b*1e9)
    M=e[e['kind']==k['MAIN_WAIT']]; main=collections.Counter(M['thread'].tolist()).most_common(1)[0][0]; W=M[(M['thread']==main)&(M['a']==0x627CC)&(M['t0']>=A)&(M['t1']<B)]; we=W['t1'].astype(np.int64); we=we[np.r_[np.diff(we)>1500000,True]]
    J=e[e['kind']==k['JOB']]; J=J[(J['a'].astype(np.int64)>>16)==8]; nm=np.array([names[i] for i in J['name']]); j0=J['t0'].astype(np.int64); j1=J['t1'].astype(np.int64)
    seqs=collections.Counter(); rows=collections.defaultdict(list); over=0; gaps=[]; chain=[]; busy=[]; tot=[]; ex=None; first=[]
    for x,y in zip(we[:-1],we[1:]):                                       # one loop of the main thread: from one end of the wait to the next
        if y-x>20e6: continue
        i,j=np.searchsorted(j0,[x,y]); 
        if j-i<3: continue
        n=nm[i:j]; s=(j0[i:j]-x)/1e6; t=(j1[i:j]-x)/1e6; seqs[' '.join(n)]+=1; g=s[1:]-t[:-1]; over+=(g<0).sum(); gaps+=g.tolist(); chain.append(t.max()-s[0]); busy.append((t-s).sum()); tot.append((y-x)/1e6); first.append(s[0])
        c=collections.Counter()
        for q,u,v in zip(n,s,t): rows[(q,c[q])].append((u,v)); c[q]+=1
        if ex is None and abs((y-x)/1e6-np.median(tot))<0.1 and len(tot)>50: ex=list(zip(n,s,t))
    print('## %s %s: %d loops, p50 %.2f ms; tasks of tm_general: first begins %.2f, last ends %.2f after it; together %.2f ms of work; overlapping pairs %d of %d'%(tag,lab,len(tot),np.median(tot),np.median(first),np.median(np.array(first)+np.array(chain)),np.median(busy),over,len(gaps)))
    g=np.array(gaps); print('   from the end of one to the begin of the next: p10 %.3f p50 %.3f p90 %.3f ms; sum a loop %.2f ms'%(*P(g,(10,50,90)),g[g>0].sum()/len(tot)))
    print('   order:',' | '.join('%s (%d)'%(a,c) for a,c in seqs.most_common(4)))
    for (q,i),v in sorted(rows.items(),key=lambda z:np.median([u for u,_ in z[1]])):
        if len(v)>0.2*len(tot): v=np.array(v); print('   %s #%d in %3.0f %% of loops: begins %.2f, ends %.2f, runs p50 %.2f p90 %.2f ms'%(q,i+1,100*len(v)/len(tot),np.median(v[:,0]),np.median(v[:,1]),*P(v[:,1]-v[:,0],(50,90))))
    if ex: print('   one loop:','; '.join('%s %.2f-%.2f'%z for z in ex))
for x in sys.argv[1:]: t,a,b,l=x.split(':'); go(t,float(a),float(b),l)
