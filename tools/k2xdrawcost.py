"""What a draw, a texture upload and a vertex upload cost the drawing thread: a fit over all frames of a session's recording.

    py -3.14 kb/tools/k2xdrawcost.py <captures/waits/....waits>      (in kb; the stretches at the end are those of 2026-12-31: change them)

Written 2026-12-31 (drawing-thread). Needs numpy and two queue threads (QUEUE_STAGE).
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode = True
import numpy as np, k2xjobs as K
W=K.W; n,e=K.load(sys.argv[1]); k=dict(W.K); k.update(K.KIND); k.update({q:64+i for i,q in enumerate(W.COUNTERS)}); I=lambda q:q.astype(np.int64); f=np.sort(I(e[e['kind']==k['FLIP']]['t0'])); N=len(f)-1; d=np.diff(f)/1e6; sec=(f[1:]-f[0])/1e9
def tally(q,fld):
    x=e[e['kind']==k[q]]; i=np.searchsorted(f,I(x['t0']),'right')-1; c=np.zeros(N); ok=(i>=0)&(i<N); np.add.at(c,i[ok],x[fld][ok].astype(float)); return c
def cover(q,ad=None):
    x=e[e['kind']==k[q]]; x=x if ad is None else x[x['a']==ad]; r=np.zeros(N); i=np.searchsorted(f,I(x['t0']),'right')-1; ok=(i>=0)&(i<N); np.add.at(r,i[ok],(I(x['t1'])-I(x['t0']))[ok]/1e6); return r
D,T,TB,VM,KB=tally('UP_VS_CONST','a'),tally('UP_TEXTURE','a'),tally('UP_TEXTURE','bytes')/1024,tally('UP_VERTEX_MAIN','a'),tally('UP_VERTEX_MAIN','bytes')/1024
idle=cover('QUEUE_STAGE',1); gw=cover('GPU_WAIT') if 'GPU_WAIT' in k else np.zeros(N); busy=d-np.minimum(idle,d)-np.minimum(gw,d)
z=(sec>36)&(sec<134)&(d<15)&(D>500); A=np.c_[np.ones(z.sum()),D[z]/1000,T[z]/100,VM[z]/1000,KB[z]/1024]; c,res,_,_=np.linalg.lstsq(A,busy[z],rcond=None); r=np.corrcoef(A@c,busy[z])[0,1]
print('the drawing thread, busy ms a frame = %.2f + %.2f per 1000 draws + %.3f per 100 texture uploads + %.2f per 1000 vertex uploads + %.2f per MB of them; r %.2f'%(*c,r))
for a,b in ((52,62),(76,84),(97,104),(106,112),(118,121),(128,132)):
    q=(sec>=a)&(sec<b); print('%3d-%3d s: %.0f fps, draws %4.0f, busy %.2f of %.2f ms, card waits %.2f; textures %3.0f, %.0f KB; vertices %.1f MB in %.0f'%(a,b,1000/d[q].mean(),D[q].mean(),busy[q].mean(),d[q].mean(),gw[q].mean(),T[q].mean(),TB[q].mean(),KB[q].mean()/1024,VM[q].mean()))
