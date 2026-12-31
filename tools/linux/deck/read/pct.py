import struct,sys,numpy as np
sys.dont_write_bytecode=True; sys.path.insert(0,'tools'); import k2xjobs as J
T=J.T;f,a,b=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]);h=open(f,'rb');h.read(8);_,nn=struct.unpack('<II',h.read(8));h.read(8);names=[]
for _ in range(nn): k,=struct.unpack('<I',h.read(4));names.append(h.read(k).decode('utf-8','replace'))
e=np.memmap(f,T,'r',offset=h.tell());fr=np.array(e['frame']);e=np.array(e[(fr>=a)&(fr<b)]);j=e[e['kind']==25];n=len(np.unique(j['frame']));w=(j['t1'].astype('i8')-j['t0'].astype('i8'))/1e3;c=j['bytes'].astype('f8')/1e3;nm=np.array(names)[j['name']]
print('wall us at 1/5/10/25/50/75/90/99 %; share of the time in the shortest half of the runs; fixed = 5 % value times runs, ms a frame')
for p in sys.argv[4:] or 'wws23 wws02 wws04 wws01 wws24 wws05 wws00 wws03 elf13 elf08 elf07 elf06 elf04 elf01 elf00'.split():
    v=np.sort(w[nm==p]);
    if len(v): print('%-6s'%p,np.percentile(v,[1,5,10,25,50,75,90,99]).round(1),'half %.0f %%'%(100*v[:len(v)//2].sum()/v.sum()),'fixed %.2f of %.2f'%(np.percentile(v,5)*len(v)/n/1e3,v.sum()/n/1e3))
fc=e[(e['kind']>=64)&(e['kind']<64+50)];
for i,x in ((3,'UP_VERTEX_MAIN'),(4,'UP_VERTEX_HOT'),(5,'UP_VERTEX_BUSY'),(6,'UP_VERTEX_OTHER')):
    q=fc[fc['kind']==64+i];print(x,'%.2f MB a frame, %.0f times'%(q['bytes'].sum()/max(len(q),1)/2**20,q['a'].sum()/max(len(q),1)))
# wws24's long ones
m=(nm=='wws24');v=c[m];print('wws24 processor time: over 500 us %d, over 1500 us %d of %d runs, together %.2f ms a frame'%((v>500).sum(),(v>1500).sum(),len(v),v[v>500].sum()/n/1e3))
fr=j['frame'][m][v>1500];print('frames of the long ones',fr[:40],'jobs in one frame',np.unique(fr,return_counts=True)[1].max() if len(fr) else 0)
