# latgaps.py RUN..: during the flicks of latency.py runs (from the first mouse movement on): how long each frame's commands waited for the queue thread (the game's flip k+1 against the queue's
# flip k; less than 0: the queue waited for the game), the game's frame times and how many were long (over 1.5 times the median), the way from the camera (the input read) to the queue showing
# that frame, and with KZ_JIT_LOG the input waits of INPUT DELAY REDUCED and the frames they made miss their blank. ms.
import re,sys,numpy as np
for name in sys.argv[1:]:
    L=open('build/runs/%s/log.txt'%name,errors='ignore').read(); ev=lambda w:np.array([int(m) for m in re.findall(r'lat %s (\d+)'%w,L)],float)/1e4
    S,F,I,C=ev('setflip'),ev('flip'),ev('input'),ev('cam'); n=min(len(S),len(F)); S,F=S[:n],F[:n]; k0=np.searchsorted(F,I[0]-200) if len(I) else n//2; k1=np.searchsorted(F,I[-1]+800)
    w=F[k0:k1-1]-S[k0+1:k1]; g=np.diff(S[k0:k1]); C=C[(C>S[k0])&(C<S[k1-2])]; j=np.searchsorted(S,C); cs=F[np.searchsorted(F,S[j])]-C # the first queue flip after the game's flip of the camera's frame
    J=[float(x) for x in re.findall(r'input ([\d.]+) ms later',L)]; nf=len(re.findall(r'jit: late',L)); long=int((g>1.5*np.median(g)).sum())
    extra=', input read %.2f ms later (median), %d frames after their blank'%(np.median(J[len(J)//3:]),nf) if J else ''
    print('%-6s %d frames: waits %s (5/50%%), game frame %s (50/95/99%%), %d long, camera -> shown %s ms (5/50/95%%)%s'%(name,len(w),np.percentile(w,[5,50]).round(2),np.percentile(g,[50,95,99]).round(2),long,np.percentile(cs,[5,50,95]).round(2),extra))
