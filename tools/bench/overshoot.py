# overshoot.py NAME ..: runs of gunfilm.py with KZ_CAM_LOG=1 (INPUT DELAY: ORIGINAL also KZ_LATENCY=1; the last number says nothing then). Per step: how far the view goes back against its own way (a view that only follows the hand does not), and what is left when the counts of mouse or stick are taken out
import re,sys,os,numpy as np
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
for n in sys.argv[1:]:
    r='build/runs/'+n; L=open(r+'/log.txt',errors='ignore').read(); m=np.load(r+'/marks.npy'); w=open(r+'/steps.txt').read().split(); print('==',n)
    for k in range(len(w)-1):
        if not re.fullmatch(r's\d',w[k]): continue
        q=np.array([[float(x) for x in g] for g in re.findall(r'frame alpha \S+ yaw (\S+) pitch \S+ mouse (\S+)',L[m[k-1]:m[k+1]])])
        if not len(q): q=np.array([[float(x),0] for x in re.findall(r'lat view \d+ (\S+) ',L[m[k-1]:m[k+1]])]) # INPUT DELAY: ORIGINAL, with KZ_LATENCY=1: the view only
        y=np.degrees(np.unwrap(np.radians(q[:,0]))); y-=y[0]; s=np.sign(y[-1]) or 1
        i=np.argmax(y*s); e=y-(q[:,1]-q[0,1])*.05; print('%-8s turned %7.2f, went back %.3f, without the counts %.3f'%(w[k-1]+'+'+w[k],y[-1],y[i]*s-y[-1]*s,np.ptp(e)))
