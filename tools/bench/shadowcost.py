# shadowcost.py RUN SECONDS ROUNDS VALUE ..: SHADOW DISTANCE (or KEY=another live setting) by turns; frame rate, processor time of all threads, graphics time, draws; the mean of the rounds
import sys,time,re,os,ctypes,collections; sys.path.insert(0,'tools/bench'); from mem import Guest,K
name,sec,rounds=sys.argv[1],float(sys.argv[2]),int(sys.argv[3]); g=Guest(name); r='build/runs/'+name; R=collections.defaultdict(list)
def cpu():
    t=[ctypes.c_uint64() for _ in range(4)]; K.GetProcessTimes(ctypes.c_void_p(g.h),*[ctypes.byref(x) for x in t]); return (t[2].value+t[3].value)/1e4
for _ in range(rounds):
    for v in sys.argv[4:]:
        open(r+'/set.txt','w').write(os.environ.get('KEY','shadow_distance')+' %s\n'%v); time.sleep(.6); n=os.path.getsize(r+'/log.txt'); c0=cpu(); f0=os.path.getsize(r+'/frames.ft'); t0=time.time(); time.sleep(sec)
        f=(os.path.getsize(r+'/frames.ft')-f0)/8 or 1; t=time.time()-t0; c=cpu()-c0; L=open(r+'/log.txt','rb').read()[n:].decode('latin1'); m=re.findall(r'gpu: flip \d+, .*?GPU ([\d.]+) ms per frame, buffer \w+, (\d+) draws',L)[-1:] or [(0,0)]
        R[v].append((f/t,c/f,float(m[-1][0]),int(m[-1][1])))
for v,x in R.items(): print(name,'%4s %%'%v,'fps',' '.join('%.0f'%y[0] for y in x),'| cpu %.1f ms | gpu %.2f ms | draws %d'%tuple(sum(y[i] for y in x)/len(x) for i in (1,2,3)),flush=True)
