"""What the engine's main thread waited for in the longest frames of a session (KZ_WAITS): py -3.14 savewait.py FILE.waits [ms]"""
import sys,struct,numpy as np
f=sys.argv[1]; lim=float(sys.argv[2]) if len(sys.argv)>2 else 15
h=open(f,'rb'); assert h.read(8)==b'KZWAITS1'; size,names_n=struct.unpack('<II',h.read(8)); n,=struct.unpack('<Q',h.read(8)); names=[]
for _ in range(names_n): k,=struct.unpack('<I',h.read(4)); names.append(h.read(k).decode('utf-8','replace'))
at=h.tell(); T=np.dtype([('t0','<u8'),('t1','<u8'),('bytes','<u8'),('kind','<u4'),('a','<u4'),('b','<u4'),('name','<u4'),('thread','<u4'),('frame','<u4')]); assert T.itemsize==size
e=np.memmap(f,T,'r',at,((__import__('os').path.getsize(f)-at)//size,)); kind=e['kind']; print('events',len(e),{int(k):int(v) for k,v in zip(*np.unique(kind[:3000000],return_counts=True))})
fl=np.sort(e['t0'][kind==1]).astype(np.int64)/1e6; d=np.diff(fl); print('frames',len(fl),'over %.0f s'%((fl[-1]-fl[0])/1e3))
N=lambda i: names[i] if i<len(names) else str(i)
K=['','FLIP','CLOSE','RECORD','SUBMIT','ACQUIRE','PRESENT','GPU_COPIES','GPU_DRAWS','RETIRE','LABEL_HELD','LABEL_NOW','LABEL_EARLY','REPORT','REPORT_WAIT','QUEUE_IDLE','QUEUE_JOB','QUEUE_LABEL','QUEUE_ASIDE','GPU_WAIT','PAGE_WAIT','DOWNLOAD','MAIN_WAIT','SPU_SLEEP','LABEL_POLL','JOB']
order=np.sort(np.argsort(d)[-int(sys.argv[3] if len(sys.argv)>3 else 12):]); t0=e['t0'].astype(np.int64)/1e6; t1=e['t1'].astype(np.int64)/1e6
for i in order:
    a,b=fl[i],fl[i+1]; near=np.where((t1>a)&(t0<b)&(t0>a-3000))[0]; sums={}
    for k in near:
        kk=int(kind[k]); 
        if kk in (22,14,15,16,17,20,19,21): key=(K[kk],hex(int(e['a'][k])) if kk in (22,20) else N(int(e['name'][k]))); sums[key]=sums.get(key,0)+min(t1[k],b)-max(t0[k],a)
    top=sorted(sums.items(),key=lambda x:-x[1])[:6]; print('  %7.2f s: %5.1f ms | %s'%((a-fl[0])/1e3,b-a,'; '.join('%s %s %.1f'%(k[0],k[1],v) for k,v in top)))
