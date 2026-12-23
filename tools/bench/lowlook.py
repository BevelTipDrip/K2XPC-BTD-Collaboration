# lowlook.py NAME OUT REC[,REC..] [HEIGHTS]: 720 lines beside the small pictures of lowres.py, each at 960x540
import sys,glob,cv2,numpy as np
n,o,recs=sys.argv[1:4]; H=(sys.argv[4] if len(sys.argv)>4 else '360').split(','); rows=[]
for r in recs.split(','):
    P=[sorted(glob.glob('build/runs/lowres_ref/*%s_720_*.bmp'%r))[-1]]+[sorted(glob.glob('build/runs/lowres_%s/*%s_%s_*.bmp'%(n,r,h)))[-1] for h in H]
    rows.append(np.hstack([cv2.resize(cv2.imread(p),(960,540),interpolation=cv2.INTER_AREA if i==0 else cv2.INTER_LINEAR) for i,p in enumerate(P)]))
cv2.imwrite(o,np.vstack(rows))
