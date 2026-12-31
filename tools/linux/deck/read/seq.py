# does a gap depend on what the next job loads? gaps by (from,to) for all pairs of workload 3 and 4 minus the recorder, and the module's own time in a frame by worker; how many jobs a module entry gives
import struct,sys,numpy as np,collections
sys.dont_write_bytecode=True; sys.path.insert(0,'tools'); import k2xjobs as J
T=J.T;f,a,b=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]);h=open(f,'rb');h.read(8);_,nn=struct.unpack('<II',h.read(8));h.read(8);names=[]
for _ in range(nn): k,=struct.unpack('<I',h.read(4));names.append(h.read(k).decode('utf-8','replace'))
e=np.memmap(f,T,'r',offset=h.tell());fr=np.array(e['frame']);e=np.array(e[(fr>=a)&(fr<b)]);n=len(np.unique(e['frame'][e['kind']==25]))
j=e[e['kind']==25];wl=j['a']>>16;nm=np.array(names)[j['name']]
G=collections.defaultdict(list)
for th in np.unique(j['thread']):
    m=(j['thread']==th)&np.isin(wl,(3,4,5));q=j[m];x=nm[m];o=np.argsort(q['t0']);q=q[o];x=x[o];s=q['t0'].astype('i8');t=q['t1'].astype('i8');g=(s[1:]-t[:-1])/1e3;ok=(g>0)&(g<60)&((q['a'][1:]>>16)==(q['a'][:-1]>>16))
    for p in np.unique(x):
        for r in np.unique(x):
            k=ok&(x[:-1]==p)&(x[1:]==r)
            if k.any(): G[(p,r)].append(g[k])
R=1.1;tot=0
for k,v in sorted(G.items(),key=lambda q:-sum(map(np.sum,q[1]))):
    v=np.concatenate(v);net=np.maximum(v-R,0).sum()/n/1e3;tot+=net
    if net>.01: print('%-6s then %-6s %6.1f a frame, middle %.1f us; less the recorder %.2f ms a frame'%(k[0],k[1],len(v)/n,np.median(v),net))
print('between jobs, all, less the recorder: %.2f ms a frame'%tot)
