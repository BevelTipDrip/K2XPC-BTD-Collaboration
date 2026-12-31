"""k2xdrawstart.py RUN: does the drawing thread wait before it can start, and for what? A k2xauto run with the waits recorded (captures/waits/auto-RUN.waits), frames grouped by their draws.

Columns in ms a frame. 'reader': the thread that reads the game's commands ahead of it (KZ_QUEUE_STAGES). Made 2026-12-31 for issue drawing-thread."""
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import numpy as np,k2xjobs as K
r=sys.argv[1]; n,e=K.load('../captures/waits/auto-%s.waits'%r); k=dict(K.W.K); k.update(K.KIND); k.update({q:64+i for i,q in enumerate(K.W.COUNTERS)}); I=lambda q:q.astype(np.int64)
F=e[e['kind']==1]; f=np.sort(I(F['t0'])); d=np.diff(f)/1e6; N=len(d); print(r,'frames',N,'threads of the flip',set(n[i] if i<len(n) else i for i in np.unique(F['thread'])[:3]) if n else '')
def cov(kind,ad=None):
    y=e[e['kind']==k[kind]]; y=y if ad is None else y[y['a']==ad]; o=np.zeros(N); i=np.searchsorted(f,I(y['t0']),'right')-1; m=(i>=0)&(i<N); np.add.at(o,i[m],(I(y['t1'])-I(y['t0']))[m]/1e6); return np.minimum(o,d)
def cnt(kind):
    y=e[e['kind']==k[kind]]; o=np.zeros(N); i=np.searchsorted(f,I(y['t0']),'right')-1; m=(i>=0)&(i<N); np.add.at(o,i[m],y['a'][m].astype(float)); return o
D=cnt('UP_VS_CONST'); s1,s0,job,lab,idle,card,aside=cov('QUEUE_STAGE',1),cov('QUEUE_STAGE',0),cov('QUEUE_JOB'),cov('QUEUE_LABEL'),cov('QUEUE_IDLE'),cov('GPU_WAIT'),cov('QUEUE_ASIDE')
ok=(d>2)&(d<12)&(D>300)
print('draws        frames  frame   drawing thread: works  has nothing: reader waits itself / reader behind | reader waits: for a job, a label, no commands, post effects | drawing waits for the card')
for a,b in ((300,1200),(1200,2000),(2000,2600),(2600,3200),(3200,3600),(3600,6000)):
    m=ok&(D>=a)&(D<b)
    if m.sum()<100: continue
    g=lambda x:x[m].mean(); print('%4d-%-6d %6d  %5.2f   %5.2f   %.2f / %.2f | %.2f  %.2f  %.2f  %.2f | %.2f'%(a,b,m.sum(),g(d),g(d-np.minimum(s1+s0+card,d)),g(s1),g(s0),g(job),g(lab),g(idle),g(aside),g(card)))
