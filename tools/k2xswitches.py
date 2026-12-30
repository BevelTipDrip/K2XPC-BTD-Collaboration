# switch.py RUN: each time the monitor goes from two refreshes a picture to one or back: the pictures and the refreshes around it
import sys,json,numpy as np
R=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',(5,))]); n=sys.argv[1]; J=json.load(open('../captures/auto/%s.json'%n)); raw=open('../captures/auto/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//48*48],R); c=np.sort(r[r['kind']==1]['v'][:,3].astype(np.int64))/1e6
v=np.load('../captures/auto/%s.refresh.npy'%n).astype(np.float64).ravel(); v=np.sort(v/(1e6 if abs(v[-1]/1e6-c[-1])<1e6 else 1e4)); a0=J['stretches'][0]['from']/1e6; b0=J['stretches'][-1]['to']/1e6
x=c[(c>a0)&(c<b0)]; k=np.histogram(v,x)[0]; g=np.diff(x); V=[(z['view'][:6],z['from']/1e6,z['to']/1e6) for z in J['stretches']]
two=np.convolve(k,np.ones(5)/5,'same')>1.5; ch=[i for i in range(3,len(two)-3) if two[i]!=two[i-1]]; print('switches:',len(ch))
for i in ch[:12]:
    t=x[i]; w=[(q,(t-f)/1e3) for q,f,u in V if f<=t<=u]; e=v[(v>x[max(0,i-5)]-1)&(v<x[min(len(x)-1,i+6)])]
    print('%s at %s: to %s | pictures apart: %s | refreshes apart: %s'%(n,'%s %.2f s'%w[0] if w else 'between views (%.1f s)'%((t-a0)/1e3),'two' if two[i] else 'ONE',' '.join('%.2f'%q for q in g[max(0,i-5):i+5]),' '.join('%.1f'%q for q in np.diff(e))))
one=[(k==1).sum()]; print('share of the time with one refresh a picture: %.0f %%'%(100*(~two).mean()))
