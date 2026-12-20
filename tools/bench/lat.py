# lat.py NAME: from "lat cam" (the player's matrix for a frame) to the flip of that frame, and how the view follows a stick turn
import re,sys,bisect
L=open('build/runs/%s/log.txt'%sys.argv[1],errors='replace').read().splitlines()
C=[(int(m[1]),float(m[2])) for l in L for m in [re.search(r'lat cam (\d+) (\S+)',l)] if m]; F=[int(m[1]) for l in L for m in [re.search(r'lat flip (\d+)',l)] if m]
f=1e7; print(len(C),'frames with the player,',len(F),'flips')
c0=len(C)//2; cams=[c for c,_ in C[c0:c0+1500]]
for off in range(-3,8):
    i0=bisect.bisect_left(F,cams[0])+off
    if i0<0 or i0+len(cams)>=len(F): continue
    d=[(F[i0+i]-c)/f*1000 for i,c in enumerate(cams)]
    if min(d)>0:
        d.sort(); print('player matrix -> flip: median %.2f ms, 95%% %.2f (frames between: %d)'%(d[len(d)//2],d[int(len(d)*.95)],off)); break
