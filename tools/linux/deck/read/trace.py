"""Each refresh in a trace of the Deck, step by step; and the misses beside the usual.  py -3.14 trace.py TRACE.txt [RUN]   (trace-cmd report -t misses.dat; misses.sh)
Times in ms before (-) or after the refresh that the step was meant for: gamescope's timer, its wake-up, painting begins, the commit call begins and ends, the kernel's worker begins and is done, the flip is told."""
import bisect,json,re,sys,numpy as np
L=re.compile(r'^\s*(.+?)-(\d+)\s+\[(\d+)\]\s+\S+\s+([\d.]+):\s+(\w+):\s*(.*)$'); vb=[]; S=dict(wake=[],paint=[],flip=[],told=[],done=[],begin=[],finish=[]); io=[]; openf={}; calls=[]; raw=[]
for l in open(sys.argv[1],encoding='utf-8',errors='replace'):
    if 'tracing_mark_write: mesa' in l: continue
    m=L.match(l)
    if not m: continue
    who,pid,cpu,t,e,x=m[1].strip(),int(m[2]),int(m[3]),float(m[4])*1e3,m[5],m[6]; raw.append((t,who,cpu,e,x))
    if e=='drm_vblank_event': vb.append(t)
    elif e=='print':
        if 'vblank timerfd wakeup' in x: S['wake'].append(t)
        elif 'paint_all (begin' in x: S['paint'].append(t)
        elif 'flip commit' in x: S['flip'].append(t)
        elif 'page_flip_handler' in x: S['told'].append(t)
        elif re.search(r': commit \d+ done',x): S['done'].append(t)
    elif e=='amdgpu_dm_atomic_commit_tail_begin': S['begin'].append(t)
    elif e=='amdgpu_dm_atomic_commit_tail_finish': S['finish'].append(t)
    elif e=='funcgraph_entry':
        g=re.search(r'([\d.]+) us\s*\|\s*(\w+)\(',x)
        if g: calls.append((t,float(g[1])/1e3,g[2],who))
        else:
            g=re.search(r'\|\s*(\w+)\(',x)
            if g: openf[pid]=(t,g[1])
    elif e=='funcgraph_exit' and pid in openf: g=re.search(r'([\d.]+) us',x); a,f=openf.pop(pid); calls.append((a,float(g[1])/1e3 if g else t-a,f,who))
vb=np.array(vb); T=np.median(np.diff(vb)); print('%d refreshes in %.1f s, %.3f ms apart; %d flips told, %d timer wake-ups'%(len(vb),(vb[-1]-vb[0])/1e3,T,len(S['told']),len(S['wake'])))
f={}
for t,d,n,w in calls: f.setdefault(n,[]).append(d)
for n,d in sorted(f.items(),key=lambda x:-len(x[1])): print('  %-32s %5d times | ms: middle %.3f, 99 %% %.3f, longest %.3f'%(n,len(d),np.median(d),np.percentile(d,99),max(d)))
A={k:np.array(v) for k,v in S.items()}
def near(a,lo,hi): i=np.searchsorted(a,[lo,hi]); return a[i[0]:i[1]]
rows=[]
for k in range(2,len(vb)-2):
    v=vb[k]; p=vb[k-1]; told=near(A['told'],v-1,v+3); r={n:(near(A[n],p+1.5,v+.5)-v).round(2).tolist() for n in ('wake','done','paint','flip','begin')}; r['finish']=(near(A['finish'],v-1,v+3)-v).round(2).tolist(); r['told']=(told-v).round(2).tolist(); r['io']=[(round(t-v,2),round(d,2)) for t,d,n,w in calls[max(0,bisect.bisect_left(calls,(p,))-3):bisect.bisect_left(calls,(v+.5,))] if n=='drm_mode_atomic_ioctl' and p<t]; r['v']=v; r['k']=k; rows.append(r)
calls.sort(); miss=[r for r in rows if not r['told']]; good=[r for r in rows if r['told']]
mid=lambda n: '%.2f (1 to 99 %%: %.2f to %.2f)'%(np.median([r[n][-1] for r in good if r[n]]),*np.percentile([r[n][-1] for r in good if r[n]],[1,99])) if any(r[n] for r in good) else '-'
print('USUAL, ms from the refresh:'); [print('  %-7s %s'%(n,mid(n))) for n in ('wake','done','paint','flip','begin','finish','told')]
print('%d refreshes without a flip (%.1f a minute)'%(len(miss),len(miss)/((vb[-1]-vb[0])/6e4)))
for r in miss[:40]: print('  %7.2f s | wake %s | frame ready %s | paint %s | commit calls %s | flip %s | worker %s'%((r['v']-vb[0])/1e3,r['wake'],r['done'],r['paint'],r['io'],r['flip'],r['begin']))
import pickle; pickle.dump((vb,raw,rows),open('../captures/deck/trace.pkl','wb'))
