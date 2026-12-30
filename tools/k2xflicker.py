# flick.py RUN ...: a variable-refresh screen at a low frame rate: how far apart the monitor's own refreshes are (NAME.refresh.npy), how many each picture gets, and how often that changes (what one sees as flicker); and every picture that is not on its beat
import sys,json,numpy as np
R=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',(5,))])
for n in sys.argv[1:]:
    J=json.load(open('../captures/auto/%s.json'%n)); raw=open('../captures/auto/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//48*48],R); c=np.sort(r[r['kind']==1]['v'][:,3].astype(np.int64))/1e6
    v=np.load('../captures/auto/%s.refresh.npy'%n).astype(np.float64).ravel(); v=np.sort(v/(1e6 if abs(v[-1]/1e6-c[-1])<1e6 else 1e4))
    for z in J['stretches']:
        a,b=z['from']/1e6+500,z['to']/1e6; e=v[(v>a)&(v<b)]; d=np.diff(e); x=c[(c>a)&(c<b)]; g=np.diff(x); P=np.median(g); k=np.histogram(e,x)[0]
        print('%s %-9s'%(n,z['view'][:9])); print('   pictures %d: off the beat by over 0.25 ms %d, 0.5 ms %d, 1 ms %d; longest %.1f'%(len(g),(abs(g-P)>.25).sum(),(abs(g-P)>.5).sum(),(abs(g-P)>1).sum(),g.max()))
        h=np.histogram(d,[0,4.5,6,7.5,8,8.6,9.5,11,13,15,18,99])[0]; print('   refreshes %.0f a second; apart, ms 0-4.5-6-7.5-8-8.6-9.5-11-13-15-18: %s'%(1000/d.mean(),' '.join(map(str,h))))
        u=np.bincount(k,minlength=6); ch=(np.diff(k)!=0).sum(); print('   refreshes for one picture: %s | that number changes %d times, %.1f a second'%(', '.join('%d: %d'%(i,q) for i,q in enumerate(u) if q),ch,ch/((b-a)/1e3)))
        big=[(round((e[i+1]-a)/1e3,1),round(d[i],1)) for i in range(1,len(d)) if abs(d[i]-d[i-1])>2.5]; print('   neighbouring refreshes differ by over 2.5 ms: %d times, first at (s, ms) %s'%(len(big),big[:6]))
