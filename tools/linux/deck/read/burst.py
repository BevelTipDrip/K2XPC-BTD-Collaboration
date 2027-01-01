"""burst.py RUN FROM TO ..: inside a burst of late pictures: each frame's parts, ms, by the time the main thread began it"""
import sys,json,numpy as np; sys.path.insert(0,'tools'); import k2xjobs as J
K=J.KIND; n=sys.argv[1]; names,E=J.load('../captures/deck/%s.waits'%n); names=list(names); j=json.load(open('../captures/deck/%s.json'%n)); t0=j['stretches'][0]['from']; a=E['t0'].astype('i8'); b=E['t1'].astype('i8')
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); p=np.fromfile('../captures/deck/%s.pace'%n,ROW); g=np.sort(p['v'][p['kind']==3][:,0].astype('i8')); g=g[np.r_[True,np.diff(g)>3e6]]; c=np.sort(p['v'][p['kind']==1][:,3].astype('i8')); c=c[c>0]
ix=lambda *s:[names.index(x) for x in s if x in names]; JB=E['kind']==K['JOB']; busy=np.isin(E['kind'],(K['MODULE'],)) | (JB & np.isin(E['name'],ix('elf00','elf01','elf04','elf06','elf07','elf08','elf09','elf11','elf13','elf17','elf18','elf15')))
G={'phys':ix('elf00','elf01','elf04'),'p01':ix('elf01'),'p00':ix('elf00'),'vis':ix('elf13','elf13 helped'),'part':ix('wws02'),'rays':ix('wws04'),'anim':ix('wws24')}
MW=E['kind']==K['MAIN_WAIT']; TK=E['kind']==K['TICK']
def ov(m,x,y): return (np.minimum(b[m],y)-np.maximum(a[m],x)).clip(0).sum()/1e6
for s,e in zip(map(float,sys.argv[2::2]),map(float,sys.argv[3::2])):
    q=g[(g>=t0+s*1e9)&(g<t0+e*1e9)]; print('%g to %g s: start | frame | main waits | tick | physics: all, elf01 longest, elf00 longest | vis part rays anim | handed over after the last')
    for x,y in zip(q,q[1:]):
        near=(a<y)&(b>x); f=lambda k:ov(near&JB&np.isin(E['name'],G[k]),x,y); L=lambda k:((b-a)[near&JB&np.isin(E['name'],G[k])].max()/1e6 if (near&JB&np.isin(E['name'],G[k])).any() else 0); h=c[(c>=x)&(c<y)]; dd=[(z-c[np.searchsorted(c,z)-1])/1e6 for z in h]
        print('  %7.3f | %5.1f | %4.1f | %4.1f | %4.1f  %4.1f  %4.1f | %4.1f %4.1f %4.1f %4.1f | %s'%((x-t0)/1e9,(y-x)/1e6,ov(near&MW,x,y),ov(near&TK,x,y),f('phys'),L('p01'),L('p00'),f('vis'),f('part'),f('rays'),f('anim'),' '.join('%.1f'%v for v in dd)))
