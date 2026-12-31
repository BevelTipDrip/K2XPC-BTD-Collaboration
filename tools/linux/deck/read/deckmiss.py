# for each refresh without a new picture in the AUTO stretch: which step was late. Steps of the picture that came late: read to the end by the queue (flip), handed over, shown; and the one before
import runpy,sys,io,contextlib,numpy as np
with contextlib.redirect_stdout(io.StringIO()): g=runpy.run_path('tools/linux/deck/read/deckplay.py')
r=g['r']; off=g['off']; k1=r[r['kind']==1]; k1=k1[np.argsort(k1['frame'],kind='stable')]; F=k1['v'][:,0].astype(np.int64); C=k1['v'][:,3].astype(np.int64); k4=r[r['kind']==4]; sh={int(a):int(b) for a,b in zip(k4['frame'],k4['v'][:,0])}; X=np.array([sh.get(int(f),0) for f in k1['frame']]); dr=(r[r['kind']==8]['v'][:,0].astype(np.int64)-off)/1e9
sec=lambda x:(x-off)/1e9; pw=g['pw']
for i in range(1,len(C)):
    if X[i] and X[i-1] and 322<sec(X[i])<587 and 25e6<X[i]-X[i-1]<2e8:
        z=pw[(pw[:,0]>X[i]-3e8)&(pw[:,0]<X[i])]
        print('%7.2f s  shown +%.1f | queue at the end of the frame +%.1f, handed over +%.1f after the one before | from there to the hand-over %.1f (before: %.1f), to the screen %.1f (%.1f) | chip %s MHz'%(sec(X[i]),(X[i]-X[i-1])/1e6,(F[i]-F[i-1])/1e6,(C[i]-C[i-1])/1e6,(C[i]-F[i])/1e6,(C[i-1]-F[i-1])/1e6,(X[i]-C[i])/1e6,(X[i-1]-C[i-1])/1e6,' '.join(str(int(v)) for v in z[-3:,1])))
print('left out by us at:',' '.join('%.1f'%x for x in dr if x>322))
