"""By second: frames the game made, late hand-overs to the screen, the line of finished frames (ms), draws and uploads a frame.

    py -3.14 kb/tools/k2xdrawsec.py <captures/waits/NAME.waits> <captures/frames/NAME.pace> <from s> <to s>      (in kb)

The line near 1 ms: no frame in hand, the game does not reach its rate, every long tick reaches the screen. Written 2026-12-31. Needs numpy.
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode = True
import numpy as np, k2xjobs as K
W=K.W; n,e=K.load(sys.argv[1]); k=dict(W.K); k.update(K.KIND); k.update({q:64+i for i,q in enumerate(W.COUNTERS)}); I=lambda q:q.astype(np.int64); f=np.sort(I(e[e['kind']==k['FLIP']]['t0'])); N=len(f)-1; d=np.diff(f)/1e6
R=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',(5,))]); raw=open(sys.argv[2],'rb').read(); r=np.frombuffer(raw[:len(raw)//48*48],R); p=r[r['kind']==1]['v'].astype(np.int64); P=np.sort(p[:,3]); line=(p[:,3]-p[:,0])/1e6; pf=p[:,0]
want=[q for q in ('UP_VS_CONST','VERTEX_KEPT','UP_VERTEX_MAIN','UP_TEXTURE','COND_DRAIN','DOWN_COUNTS','SPU_RUN_NS','BAR_DEPTH_READ','PARTICLES_KEPT','RAY_CASTS') if q in k]; T={}
for q in want:
    x=e[e['kind']==k[q]]; i=np.searchsorted(f,I(x['t0']),'right')-1; c=np.zeros(N); b=np.zeros(N); ok=(i>=0)&(i<N); np.add.at(c,i[ok],x['a'][ok].astype(float)); np.add.at(b,i[ok],x['bytes'][ok].astype(float)); T[q]=(c,b)
sec=((f[1:]-f[0])//1000000000).astype(int); print('sec made pres>6 line | '+' '.join('%11s'%q[:11] for q in want))
for s in range(int(sys.argv[3]),int(sys.argv[4])):
    z=sec==s; a=f[0]+s*10**9; q=P[(P>=a)&(P<a+10**9)]; g=np.diff(q)/1e6; m=(pf>=a)&(pf<a+10**9)
    if z.sum()>50: print('%3d %4d %4d %5.1f | '%(s,z.sum(),(g>6).sum(),np.median(line[m]))+' '.join('%11.0f'%T[q][0][z].mean() for q in want))
