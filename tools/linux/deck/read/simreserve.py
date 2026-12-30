"""How long a done frame waits with FRAME RESERVE and LEAD BEFORE REFRESH, without the game: the recorder's gate behind a limiter (place_free) and the call tied to the refresh (choose, beat_for, line_right; gpu/vk.cpp, linux/src/display_sync.cpp).  py -3.14 simreserve.py   Written 2026-12-29 (present-thread)."""
import numpy as np, math
rng=np.random.default_rng(1)
# 1. UNCAPPED behind a limiter that holds each call until T after the last return (RTSS): the recorder's gate (place_free)
def limiter(p,N=20000,T=4.219):
    ret=0.; done_prev=0.; calls=[];waits=[]; rec=0.; rets=[0.,0.]
    for k in range(N):
        w=.7+abs(rng.normal(0,.25))+(2.5*rng.random() if rng.random()<.03 else 0)      # last batch and card, ms; now and then longer
        # frame k may take its image: nothing in the call or behind it (p=0): at the return of k-1; else (100-p)% of a frame after the return of k-2, but one place only: never before the return of k-2
        free=rets[-1] if p==0 else max(rets[-2]+T*(100-p)/100, rets[-2]); free=min(free,rets[-1]) if p else free
        s=max(rec,free); done=s+w; rec=done; c=max(done,rets[-1]+.02); r=max(c+.05,rets[-1]+T) if c-rets[-1]<T else c+.05
        rets=[rets[-1],r]; calls.append(c); waits.append(c-done)
    d=np.diff(calls[100:]); return np.mean(waits), 1000/np.percentile(d,99),1000/np.percentile(d,99.9)
print('UNCAPPED behind a limiter at 237: reserve, the done frame waits (ms), present calls 1 % / 0.1 % low')
for p in (0,25,50,75,100): print('  %3d %%  %.2f   %3.0f / %3.0f'%((p,)+limiter(p)))
# 2. The Deck: choose() moves the blanks, beat_for picks the refresh, line_right puts whole refreshes right
def deck(p,lead,T,frames=1,N=12000,hitch=(4000,8000),seed=1,auto=5.):
    global rng; rng=np.random.default_rng(seed); every=T*frames; s=auto if p<0 else (every*p/100 if p else min(auto,1.)); shift=0.; last=None; es=[]; twice=drops=late=0; sm=0;n=nl=0; done_hist=[]; t0=0.; phi=3.; drop=False; missed=0; look=0
    for k in range(N):
        t0+=every
        if k in hitch: t0+=T*2.6                                         # a stutter: the game stands for a while and goes on
        # the blanks go where nine of ten frames are done lead+slack before a refresh (known only within one refresh), .15 ms a frame at most
        want=(-(lead+s)-1.2-0)%T; cur=(t0+phi)%T; d=want-cur; d-=round(d/T)*T; phi+=max(-.15,min(.15,d)) if k%8==0 or True else 0
        if drop: drop=False; drops+=1; continue
        done=t0+phi+rng.normal(0,.5)
        now=max(done,last or 0); at=-lead; w=(last+every) if last is not None else now
        if now-w>T*.6: w+=math.ceil((now-w)/T-.6)*T
        t=at+round((w-at)/T)*T
        if last is not None and t-last<every-T*.5: t+=T
        # line_right
        if n==0: first=done
        sm+=t-done; nl+=t<done; n+=1
        if n==30:
            off=sm/n-s; ok=nl<3; always=nl>=27 and abs((done-first)/(29*every)-1)<.03; sm=0;n=nl=0
            if always: t+=T; twice+=1; look=k+900                                    # every frame too late though the game holds its rate: one refresh later for good
            elif (p>=0 or k<look) and ok and abs(off)>=.55*T:
                if off<0: t+=T; twice+=1
                else: drop=True
        c=max(t,done); missed+=done>t+.3; last=t; es.append(c-done)
    e=np.array(es); return s,np.mean(e[1500:3900]),np.mean(e[6000:7900]),np.mean(e[-1500:]),twice,drops,missed
print('Deck: Hz, fps, reserve, lead | wanted wait, before the stutters, after the first, after the second (ms) | pictures twice, frames left out, too late')
bad=[]
for seed in range(12):
    for hz,fr in ((60,1),(60,2),(90,1),(90,2),(45,1),(120,1)):
        for lead in (4.,9.,14.):
            for p in (-1,0,25,50,75,100):
                r=deck(p,lead,1000/hz,fr,hitch=(3000+37*seed,7000+91*seed),seed=seed); w=r[0]+1.2
                if max(abs(x-w) for x in (r[1] if seed==0 else w,r[2],r[3]))>1.5: bad.append((hz,hz//fr,p,lead,seed)+tuple(round(x,1) for x in r[:4])+r[4:])
print(12*6*3*6,'cases, not at the wanted wait:',len(bad)); [print('  ',b) for b in bad[:12]]
