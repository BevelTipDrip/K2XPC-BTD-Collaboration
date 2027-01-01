"""lateby.py RUN: for each group of late pictures: the longest main-thread frame in the 50 ms before, and what it was full of"""
import sys,json,numpy as np; sys.path.insert(0,'tools'); import k2xjobs as J
K=J.KIND; n=sys.argv[1]; names,E=J.load('../captures/deck/%s.waits'%n); names=list(names); j=json.load(open('../captures/deck/%s.json'%n)); t0=j['stretches'][0]['from']; a=E['t0'].astype('i8'); b=E['t1'].astype('i8')
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); p=np.fromfile('../captures/deck/%s.pace'%n,ROW); c=np.sort(p['v'][p['kind']==1][:,3].astype('i8')); c=c[(c>t0)&(c<t0+46e9)]; d=np.diff(c)/1e6; L=c[1:][d>13]; g=np.sort(p['v'][p['kind']==3][:,0].astype('i8')); g=g[np.r_[True,np.diff(g)>3e6]]
JB=E['kind']==K['JOB']; I=lambda *s:np.isin(E['name'],[names.index(x) for x in s if x in names]); sel={'tick':E['kind']==K['TICK'],'main waits':E['kind']==K['MAIN_WAIT'],'phys':JB&I('elf00','elf01','elf04'),'vis':JB&I('elf13','elf13 helped'),'part':JB&I('wws02'),'rays':JB&I('wws04'),'anim':JB&I('wws24'),'geo':JB&I('elf08','elf09','elf06','elf07')}
ov=lambda m,x,y:(np.minimum(b[m],y)-np.maximum(a[m],x)).clip(0).sum()/1e6
G=np.split(L,np.flatnonzero(np.diff(L)>1e8)+1); base=g[(g>t0)&(g<t0+46e9)]; print(n,'%d late in %d groups; an ordinary frame %.1f ms'%(len(L),len(G),np.median(np.diff(base))/1e6))
for q in G:
    f=[(x,y) for x,y in zip(g,g[1:]) if y>q[0]-6e7 and x<q[-1]]; x,y=max(f,key=lambda z:z[1]-z[0]) if f else (q[0]-2e7,q[0]); near=(a<y)&(b>x)
    print('  %6.2f s: %2d late | longest main frame %4.1f ms | %s'%((q[0]-t0)/1e9,len(q),(y-x)/1e6,' '.join('%s %.1f'%(k,ov(near&m,x,y)) for k,m in sel.items())))
