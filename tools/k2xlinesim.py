# The input wait and the frame that stands in the line: the rule as it is, and with one more question (has the frame before been let go yet?). A model, with the times of run qi-60; not the game
import numpy as np
def run(P,asks,need=1.27,work=.5,quick=(.5,3.2),n=20000,drain=True):
    rng=np.random.default_rng(3); out=[]
    line=1; t=0.; stood=0; longer=False; flips=[-.77]; let=[]; k=0; waits=0; n_line=0; relapses=0; was=1; delay=[]
    flip=-.77; released=-P      # flips the game has asked for; blank j is at j*P and lets the oldest waiting frame go
    asked=[-.77-P,-.77]; gone=0; first=-1   # frame i is let go at the first blank after it was asked for and after the one before it
    prev_go=0.; before=-P
    for i in range(n):
        c=max(flip+rng.uniform(*quick),before+rng.uniform(2,4.5))          # the game goes on when the queue is through with the frame before the last (as recorded: 2 to 5 ms after its beat)
        last_blank=np.floor(c/P)*P; b=last_blank+P
        if asks and flip>last_blank: b+=P           # the frame before has not been let go: the next beat is its own
        if longer: b+=P; longer=False
        cam=max(c,b-need) if b-need>c+.2 else c
        flip=cam+work+rng.normal(0,.05)
        go=max(np.ceil(flip/P)*P,prev_go+P); before=prev_go; prev_go=go; w=go-flip; standing=w>P*.9; n_line+=standing; relapses+=standing and not was; was=standing; delay.append(go-cam)
        stood=stood+1 if standing else 0
        if drain and stood>=60: longer=True; stood=0
    return 'a frame stands in the line in %5.1f %% of the frames, came back %4d times; input to the start of drawing %5.1f ms (middle)'%(100*n_line/n,relapses,np.median(delay))
for P,name in ((16.667,'60'),(8.333,'120'),(11.111,'90')):
    print(name,'as it is     ',run(P,False)); print(name,'with the question',run(P,True))
