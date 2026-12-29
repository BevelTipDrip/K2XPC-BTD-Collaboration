"""When do our frames reach gamescope, before the refresh they are meant for, and which of them come too late?  (after trace.py)   py -3.14 arrive.py [seconds of the trace that count]"""
import pickle,re,sys,numpy as np
vb,raw,rows=pickle.load(open('../captures/deck/trace.pkl','rb')); lim=float(sys.argv[1]) if len(sys.argv)>1 else 1e9; e0=vb[0]; call=[]; com=[]; push=[]; wake=[]; done={}
for t,who,cpu,e,x in raw:
    if t>e0+lim*1e3: break
    if e=='sched_waking' and who.startswith('gpu presenter') and 'comm=gamescope-wl' in x: call.append(t)
    elif e=='print':
        if 'xwayland_surface_commit' in x: com.append(t)
        elif 'vblank timerfd wakeup' in x: wake.append(t)
        else:
            m=re.search(r'pushing wait for commit (\d+)',x)
            if m: push.append((t,int(m[1])))
            m=re.search(r': commit (\d+) done',x)
            if m: done[int(m[1])]=t
call=np.array(call); com=np.array(com); wake=np.array(wake); vb=vb[vb<e0+lim*1e3]
# one call: the first waking of a burst
call=call[np.r_[True,np.diff(call)>5]]; ph=lambda a:np.array([t-vb[np.searchsorted(vb,t)] for t in a if np.searchsorted(vb,t)<len(vb)])
H=lambda v:' '.join('%4d'%x for x in np.histogram(v,np.arange(-17,.1,1))[0])
print('ms before the refresh:      ',' '.join('%4d'%x for x in range(-17,0))); print('our call reaches it, frames:',H(ph(call))); print('it has taken the frame in:  ',H(ph(np.array([t for t,_ in push])))); print('it wakes to choose:         ',H(ph(wake)))
d=[]
for t in call:
    i=np.searchsorted(com,t-.05); 
    if i<len(com) and com[i]-t<14: d.append(com[i]-t)
d=np.array(d); print('from our call to its taking note, ms: middle %.2f, 95 %% %.2f, 99 %% %.2f, longest %.1f; over 1 ms: %d of %d'%(np.median(d),*np.percentile(d,[95,99]),d.max(),(d>1).sum(),len(d)))
bad=[r for r in rows if not r['told'] and r['v']<e0+lim*1e3]; print('refreshes without a flip: %d'%len(bad))
for r in bad:
    v=r['v']; k=np.searchsorted(vb,v); lo=vb[k-1]; c=call[(call>lo-1)&(call<v)]-v; m=np.array([t for t,_ in push]); m=m[(m>lo-1)&(m<v)]-v; W=wake[(wake>lo)&(wake<v+.5)]-v
    why='no frame came at all' if not len(c) else 'our frame came after its choice' if len(m)==0 or (len(W) and m[-1]>W[-1]) else 'frame there in time'
    print('  %6.2f s | our call %s | taken in %s | it chooses %s | worker %s | %s'%((v-e0)/1e3,np.round(c,2),np.round(m,2),np.round(W,2),r['begin'],why))
