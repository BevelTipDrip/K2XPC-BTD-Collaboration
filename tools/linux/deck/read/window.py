"""window.py: the main thread's own work in each 11.1 ms from the start of a logic tick on (run mi-1: every tick and every soldier timed), and a model of where the soldiers' part should lie. The model's ordinary frames vary by a guess:
it says which way is better, not by how much; it was wrong about the way that was tested.  From kb/. Made 2027-01-02."""
import sys,json,numpy as np; sys.path.insert(0,'tools'); import k2xjobs as J
n='mi-1'; p='../captures/deck/%s'%n; s=json.load(open(p+'.json'))['stretches'][0]; z0,z1=s['from']/1e6,s['to']/1e6; names,E=J.load(p+'.waits'); K=J.KIND; a=E['t0'].astype('i8')/1e6; b=E['t1'].astype('i8')/1e6; k=E['kind']
M=np.loadtxt(p+'.minds',dtype=np.uint64,converters={1:lambda s:int(s,16)},encoding='latin1'); L=M[:,0]==8; sa=M[L,2].astype('i8')/1e6; sd=M[L,3].astype('f8')/1e6; o=np.argsort(sa); sa,sd=sa[o],sd[o]
T=k==K['TICK']; ta,tb=np.sort(a[T]),np.sort(b[T]); w=(ta>z0)&(ta<z1); i=np.searchsorted(sa,ta[w]); i=np.minimum(i,len(sa)-1); gap=sa[i]-ta[w]; print('the second part begins after the tick by ms: middle %.1f, 5 to 95 %% %.1f to %.1f'%(np.median(gap),*np.percentile(gap,(5,95))))
W=k==K['MAIN_WAIT']; oo=np.argsort(a[W]); wa,wb=a[W][oo],b[W][oo]; cw=np.r_[0,np.cumsum(wb-wa)]
def work(x,y): # own ms of the main thread between two times
    u,v=np.searchsorted(wa,(x,y)); return (y-x)-(cw[v]-cw[u])
X=np.arange(z0+50,z1-100,11.117); base=np.array([work(x,x+11.117) for x in X]); print('own work in 11.1 ms: mean %.2f'%base.mean())
t=ta[w]; t=t[(t>z0+20)&(t<z1-100)]; print('own work of the main thread in each 11.1 ms from the start of a tick on:',' '.join('%.1f'%np.mean([work(x+11.117*q,x+11.117*(q+1)) for x in t]) for q in range(6)))
d=tb[w]-ta[w]; A=sd[i]; rng=np.random.default_rng(1); O=max(base.mean()-(d.mean()+A.mean())/6.0,1); print('a tick %.1f, the soldiers %.1f, an ordinary frame without both %.2f ms'%(d.mean(),A.mean(),O))
noise=rng.gamma(9,O/9,(200,len(d)*6)) # an ordinary frame varies: shape from nothing but a guess, the same for all ways
def late(way,ahead=2): # way: what part of the soldiers' work lies in each frame after the tick's; backlog against a beat of 11.1 ms; missed: more behind than the frames ahead hold
    r=[]
    for m in noise:
        f=m.copy(); f[0::6]+=d
        for q,share in enumerate(way): f[q+1::6]+=A*share
        x=0.; bad=0
        for g in f:
            x=max(0.,x+g-11.117)
            if x>11.117*(ahead-1): bad+=1; x-=11.117
        r.append(bad)
    return np.mean(r)
for name,way in (('as it is: all in the 1st frame after the tick',(1,0,0,0,0)),('in two, 1st and 2nd (what was tested)',(.5,.5,0,0,0)),('all in the 3rd',(0,0,1,0,0)),('in two, 3rd and 4th',(0,0,.5,.5,0)),('in three, 3rd to 5th',(0,0,.34,.33,.33)),('in two, 4th and 5th',(0,0,0,.5,.5))): print('   %-48s missed in the model %6.1f'%(name,late(way)))
