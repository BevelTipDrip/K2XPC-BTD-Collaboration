"""One moment of the trace, everything that matters: py -3.14 tracelook.py SECOND [before ms] [after ms]   (after trace.py)"""
import pickle,sys,numpy as np
vb,raw,rows=pickle.load(open('../captures/deck/trace.pkl','rb')); c=vb[0]+float(sys.argv[1])*1e3; k=np.argmin(np.abs(vb-c)); v=vb[k]; A=float(sys.argv[2]) if len(sys.argv)>2 else 20; B=float(sys.argv[3]) if len(sys.argv)>3 else 2; print('--- refresh at %.3f s, ms from it'%((v-vb[0])/1e3))
for t,who,cpu,e,x in raw:
    if v-A<t<v+B:
        if e=='sched_switch':
            n=x.split('next_comm=')[1].split(' next_pid')[0]; p=x.split('prev_comm=')[1].split(' prev_pid')[0]; st=x.split('prev_state=')[1].split(' ')[0]
            if 'gamescope-xwm' in (n,p): print('%8.3f  cpu%d %s'%(t-v,cpu,('xwm runs' if n=='gamescope-xwm' else 'xwm stops (%s) -> %s'%(st,n))))
        elif e=='sched_waking':
            if 'comm=gamescope-xwm' in x: print('%8.3f  xwm woken by %s'%(t-v,who))
            elif 'comm=gamescope-wl' in x and 'presenter' in who: print('%8.3f  OUR PRESENT reaches gamescope-wl (from %s)'%(t-v,who))
        elif e in('drm_vblank_event',): print('%8.3f  === REFRESH'%(t-v))
        elif e=='print' and x.strip(): 
            y=x.replace('tracing_mark_write:','').strip()
            if y: print('%8.3f  %s: %s'%(t-v,who,y[:90]))
        elif e.startswith('amdgpu_dm') : print('%8.3f  %s %s'%(t-v,who,e[17:]))
        elif e.startswith('funcgraph') and 'atomic' in x: print('%8.3f  %s %s'%(t-v,who,x[:70]))
