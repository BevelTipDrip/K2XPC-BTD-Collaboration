# smooth.py NAME ..: runs of gunfilm.py with KZ_LATENCY=1 and steps in which stick or mouse is held: how evenly the view turns from frame to frame (GitHub issue 33)
import re,sys,os,numpy as np
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
for n in sys.argv[1:]:
    L=open('build/runs/%s/log.txt'%n,errors='ignore').read(); m=np.load('build/runs/%s/marks.npy'%n); s=open('build/runs/%s/steps.txt'%n).read().split(); print('==',n,'FATAL' if 'FATAL' in L else '')
    for k,w in enumerate(s[:-1]):
        if not w.startswith('hold'): continue
        q=np.array([[int(a)/1e4,float(b)] for a,b in re.findall(r'lat view (\d+) (\S+) ',L[m[k]:m[k+1]])]); q=q[np.r_[True,np.diff(q[:,0])>1.5]] # two lines for a frame
        d=np.abs(np.diff(np.degrees(np.unwrap(np.radians(q[:,1]))))); t=np.diff(q[:,0]); v=d.mean(); print('  %-7s %4d frames of %.2f ms (sd %.2f, longest %.1f): %.4f degrees a frame; from frame to frame it changes by %5.1f %%, sd %5.1f %%, speed (turn by time) sd %5.1f %%'%(w,len(d),t.mean(),t.std(),t.max(),v,100*np.abs(np.diff(d)).mean()/v,100*d.std()/v,100*np.std(d/t)/np.mean(d/t)))
