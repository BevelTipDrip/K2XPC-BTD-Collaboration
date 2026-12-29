# evenness.py FILE [FROM TO]: how even the frames of a run are, from KZ_PACE_LOG (runtime/src/pacing.cpp); FROM, TO in seconds from the start of the file.
# shown: the time between two pictures as they go to the screen (what a frame time graph shows); world: how far the game's time moved on between them; off: the difference of the two, which is what
# the eye sees as judder and no counter shows; view: the same for the moment at which the camera took the mouse or stick. In ms and % of a frame. age: from the moment a picture shows to the screen.
import sys,numpy as np
def report(path,a=None,b=None):
    d=np.fromfile(path,dtype='<u8'); d=d[:len(d)//3*3].reshape(-1,3); what=(d[:,0]>>32).astype(int); t=d[:,1].astype(np.int64); v=d[:,2].astype(np.int64); s=t.min(); a=s if a is None else a; b=t.max() if b is None else b
    took={}; c=0 # by the time a picture shows: when its camera read the input
    for w,x,y in zip(what,t,v):
        if w==12: c=x
        elif w==2 and y: took[y]=c; c=0
    k=(what==9)&(t>=a)&(t<=b)&(v>0); T=t[k]; o=np.argsort(T); T=T[o]; V=v[k][o]; C=np.array([took.get(x,0) for x in V],dtype=np.int64)
    def pair(X): x=np.diff(X)/1e6; return x
    dt,dw,dc=pair(T),pair(V),pair(C); ok=(dt<100)&(dw<100)&(dw>0); dt,dw,dc=dt[ok],dw[ok],dc[ok]
    if len(dt)<50: print('  too few pictures',len(dt)); return
    m=dt.mean(); med=np.median(dt); p=lambda x:' '.join('%6.2f'%q for q in np.percentile(x,[1,5,50,95,99])); g=(np.abs(dc)<100)&(dc!=0)
    print('  %d pictures, %.2f fps; age %.1f ms (95 %%: %.1f)%s'%(len(dt),1000/m,np.mean(T-V)/1e6,np.percentile(T-V,95)/1e6,', input %.1f ms before the screen'%(np.mean((T-C)[C>0])/1e6) if (C>0).any() else ''))
    print('  shown  sd %5.1f %%   1 5 50 95 99 %%: %s ms   within 5 %%: %3.0f %%, over 1.5 frames: %d, change from frame to frame %.1f %%'%(100*dt.std()/m,p(dt),100*np.mean(abs(dt-med)<.05*med),(dt>1.5*med).sum(),100*np.abs(np.diff(dt)).mean()/m))
    print('  world  sd %5.1f %%   1 5 50 95 99 %%: %s ms'%(100*dw.std()/m,p(dw)))
    print('  off    sd %5.1f %%   1 5 50 95 99 %%: %s ms'%(100*(dt-dw).std()/m,p(dt-dw)))
    if g.sum()>50: x=(dt-dc)[g]; print('  view   sd %5.1f %%   1 5 50 95 99 %%: %s ms   (off from the picture)'%(100*x.std()/m,p(x)))
    c=(what==10)&(t>=a-5e9)&(t<=b)
    if c.any(): print('  outside limit: '+', '.join('%.1fs %s'%((x-a)/1e9,'%.2f fps'%(1e9/y) if y else 'none') for x,y in list(zip(t[c],v[c]))[:8]))
    h=v[(what==11)&(t>=a)&(t<=b)]/1e6
    if len(h): print('  held back in the present 5 50 95 %%: %s ms'%' '.join('%.2f'%x for x in np.percentile(h,[5,50,95])))
if __name__=='__main__':
    d=np.fromfile(sys.argv[1],dtype='<u8'); s=int(d[:len(d)//3*3].reshape(-1,3)[:,1].min()); report(sys.argv[1],*([s+int(float(x)*1e9) for x in sys.argv[2:4]] if len(sys.argv)>3 else []))
