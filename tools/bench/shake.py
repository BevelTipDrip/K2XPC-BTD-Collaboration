# shake.py RUN MODE ..: a grenade at the wall/ground close by; how far the picture moves from its place (pixels of 640x360) while it goes off
import sys,time,re,os,cv2,numpy as np
name=sys.argv[1]; r='build/runs/'+name; k=int(time.time())%100000*100; rows=[]
def setl(s): open(r+'/set.txt','w').write(s+'\n')
def key(s,t): open(r+'/kbm.txt','w').write(s); time.sleep(t); open(r+'/kbm.txt','w').write('')
def shot():
    global k; k+=1; setl('shot %d'%k); q=r+'/shots/live_%d.bmp'%k
    for _ in range(80):
        time.sleep(.01)
        if os.path.exists(q): break
    time.sleep(.03); i=cv2.imread(q); os.remove(q); return cv2.resize(i,(640,360),interpolation=cv2.INTER_AREA)
W=cv2.createHanningWindow((320,140),cv2.CV_32F); G=lambda i:cv2.Laplacian(cv2.GaussianBlur(cv2.cvtColor(i,cv2.COLOR_BGR2GRAY)[60:200,120:440].astype('f4'),(5,5),0),cv2.CV_32F)
for m in sys.argv[2:]:
    setl('cheat_god '+m); time.sleep(1.2); ref=G(shot()); n=os.path.getsize(r+'/log.txt'); key('g',.15); t=time.time(); D=[]; I=[]
    while time.time()-t<7.5:
        i=shot(); (x,y),c=cv2.phaseCorrelate(ref,G(i),W); D.append((time.time()-t,x,y,c)); I.append(i)
    L=open(r+'/log.txt','rb').read()[n:].decode('latin1'); hits=re.findall(r'player is hit, (.*?)\r',L)
    print('god',m,'hits',hits[:4],'taken',re.findall(r'cheats: hit, ([\d.]+) left',L)); print(' '.join('%.1f:%.1f,%.1f(%.2f)'%d for d in D if d[0]>1.5 and d[3]>.05))
    j=len(I)-24; rows.append(np.hstack([cv2.resize(i,(240,135)) for i in I[max(0,j-12):][::3][:8]]))
setl('cheat_god 0'); cv2.imwrite(r+'/shake.png',np.vstack(rows))
