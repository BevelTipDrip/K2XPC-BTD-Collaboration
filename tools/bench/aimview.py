# aimview.py NAME ..: runs of gunfilm.py with KZ_CAM_LOG=1. For every step: how the view of each frame agrees with the mouse. The degrees a count turns are fitted; what is left over is the view doing something of its own
# (GitHub issue 22). "tick": how far the engine's own heading at its 15 logic ticks a second is from what the mouse asked.
import sys,re,numpy as np,os
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
F=re.compile(r'(\d+) frame alpha (\S+) yaw (\S+) pitch (\S+) mouse (\S+) (\S+), eye (\S+) (\S+) (\S+) turned (\S+) (\S+) roll (\S+) aims (\d)'); T=re.compile(r'(\d+) tick mouse (\S+) (\S+) pitch (\S+) zoom (\S+) on (\d) limits (\S+) (\S+) heading (\S+) sum (\S+) (\S+) aim (\S+)')
for n in sys.argv[1:]:
    r='build/runs/'+n; L=open(r+'/log.txt',errors='ignore').read(); m=np.load(r+'/marks.npy'); w=open(r+'/steps.txt').read().split()
    print('==',n)
    for k in range(len(w)-1):
        q=np.array([[float(x) for x in g] for g in F.findall(L[m[k]:m[k+1]])]); t=np.array([[float(x) for x in g] for g in T.findall(L[m[k]:m[k+1]])])
        if len(q)<8: print('%-10s %d frames'%(w[k],len(q))); continue
        y=np.degrees(np.unwrap(np.radians(q[:,2]))); p=q[:,3]; s=''
        for a,c,nm in ((y,q[:,4],'yaw'),(p,q[:,5],'pitch')):
            c=c-c[0]
            if np.ptp(c)<30: s+=' %s moves %.3f by itself;'%(nm,np.ptp(a)); continue
            K=np.polyfit(c,a,1); e=a-np.polyval(K,c); v=np.abs(np.diff(e)); s+=' %s %.5f deg a count, off by p50 %.3f p99 %.3f max %.3f, jumps between frames p99 %.3f max %.3f;'%(nm,K[0],np.median(np.abs(e)),np.percentile(np.abs(e),99),np.abs(e).max(),np.percentile(v,99),v.max())
        if len(t)>4:
            h=np.degrees(np.unwrap(np.radians(t[:,8]))); d=(h-h[0]); u=t[:,9]-t[0,9]; g=np.sign(np.dot(d,u)) or 1; s+=' tick: heading off by max %.3f, pitch max %.3f, zoom %s aim %s'%(np.abs(g*d-u).max(),np.abs((t[:,3]-t[0,3])-(t[:,10]-t[0,10])).max(),sorted(set(t[:,4])),sorted(set(t[:,11])))
        print('%-10s aims %d%s roll %.3f..%.3f'%(w[k],np.median(q[:,12]),s,q[:,11].min(),q[:,11].max()))
