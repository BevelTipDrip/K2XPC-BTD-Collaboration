# shimmer.py RUN "4096 4097" [COUNTS]: how much the picture flickers while the view turns slowly and stands still: for each value of SHADOW QUALITY frames in a row, and of each the part that is neither in the frame before nor in the one after
import sys,time,os,glob,numpy as np
from PIL import Image
run,V=sys.argv[1],sys.argv[2].split(); r='build/runs/'+run; k=int(time.time())%10000*100
def put(f,s):
    open(r+f+'.n','w').write(s)
    for _ in range(200):
        try: os.replace(r+f+'.n',r+f); return
        except OSError: time.sleep(.005)
def shot(v):
    global k; k+=1; put('/set.txt','shadows %s\nshot %d\n'%(v,k)); q=r+'/shots/live_%d.bmp'%k; t=time.time()
    while time.time()-t<3:
        if os.path.exists(q) and os.path.getsize(q)>1e6: time.sleep(.03); i=np.asarray(Image.open(q).convert('L')).astype(np.int16); os.remove(q); return i
        time.sleep(.004)
put('/lua.txt','GetPlayer():SetInvulnerable(true) return "ready"\n'); time.sleep(1)
for rnd in range(2):
    for v in V:
        put('/set.txt','shadows %s\n'%v); time.sleep(1); P=[shot(v) for _ in range(7)]
        d=[np.minimum(abs(P[i]-P[i-1]),abs(P[i]-P[i+1]))*(np.sign(P[i]-P[i-1])==np.sign(P[i]-P[i+1])) for i in range(1,6)]; print(run,'shadows',v,'standing: pixels that flash by more than 6: %.3f %%, 20: %.3f %%'%tuple(100*np.mean([(x>n).mean() for x in d]) for n in (6,20)),flush=True)
import cv2 # the same while the view turns slowly: each frame moved onto the one before, what is left of the fine structure
put('/kbm.txt','look/60/0')
R={v:[] for v in V}
for rnd in range(4):
    for v in V:
        put('/set.txt','shadows %s\n'%v); time.sleep(.4); P=[shot(v).astype(np.float32) for _ in range(5)]
        for a,b in zip(P,P[1:]):
            a,b=[x[500:1000,300:1500] for x in (a,b)]; fl=cv2.calcOpticalFlowFarneback(a.astype(np.uint8),b.astype(np.uint8),None,.5,4,25,3,5,1.1,0); y,x=np.mgrid[0:a.shape[0],0:a.shape[1]].astype(np.float32); w=cv2.remap(b,x+fl[...,0],y+fl[...,1],cv2.INTER_LINEAR); e=abs(w-a)[20:-20,20:-20]; R[v].append(((e>8).mean()*100,e.mean()))
put('/kbm.txt','')
for v in V: print(run,'shadows',v,'turning: %.3f %% of pixels differ by more than 8 after moving, mean %.3f (%d pairs)'%(*np.mean(R[v],0),len(R[v])))
