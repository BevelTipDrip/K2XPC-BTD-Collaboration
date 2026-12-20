# flash.py RUN: finds single pictures whose edges or middle differ from the pictures before and after (KZ_SHOT)
import cv2,glob,sys,numpy as np
F=sorted(glob.glob('build/runs/%s/shots/[0-9]*.bmp'%sys.argv[1])); E=[]
for f in F:
    i=cv2.imread(f); s=cv2.resize(i,(320,180),interpolation=cv2.INTER_AREA).astype(float).mean(axis=2); E.append((s[10:60,:6].mean(),s[:,155:165].mean(),s[60:100,-6:].mean(),s[:8,:8].mean(),s[-8:,-8:].mean()))
E=np.array(E); d=np.abs(2*E[1:-1]-E[:-2]-E[2:])/2; o=np.sign(E[1:-1]-E[:-2])==np.sign(E[1:-1]-E[2:]); hit=[k+1 for k in range(len(d)) if ((d[k]>6)&o[k]).any()]
print(len(F),'pictures',len(hit),'odd ones'); 
for k in hit[:25]: print(F[k][-10:-4],E[k-1].round(1),E[k].round(1),E[k+1].round(1))
