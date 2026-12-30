import sys,time,re,numpy as np
n=sys.argv[1]; r='build/runs/%s/'%n; L=lambda:open(r+'log.txt',errors='ignore').read()
def put(s):
    for _ in range(200):
        try: open(r+'kbm.txt','w').write(s); return
        except OSError: time.sleep(.005)
t=time.time(); time.sleep(5)
while time.time()-t<100 and 'the player enters with' not in L(): time.sleep(.2)
time.sleep(3); steps=[('hip','look/200/0',1.2),('raise','mouse2',1.2),('aim','mouse2 look/200/0',1.2),('zoom','mouse2 wheelup',.12),('z1','mouse2',.8),('aim2','mouse2 look/200/0',1.2),('zoom','mouse2 wheelup',.12),('z1','mouse2',.8),('aim3','mouse2 look/200/0',1.2),('lower','',1),('hip2','look/200/0',1.2),('end','',.2)]
m=[]
for w,k,d in steps: m.append((w,len(L()))); put(k); time.sleep(d)
T=L(); F=re.compile(r'frame alpha (\S+) yaw (\S+) pitch (\S+) mouse (\S+) (\S+),'); o=[]
for (w,a),(_,b) in zip(m,m[1:]):
    q=np.array([[float(x) for x in g] for g in F.findall(T[a:b])])
    if len(q)<8 or np.ptp(q[:,3])<30: continue
    y=np.degrees(np.unwrap(np.radians(q[:,1]))); K=np.polyfit(q[:,3],y,1); f=re.findall(r'zoom: .*factor (\S+)',T[:b]); o.append('%s %.5f deg a count, off by max %.3f, factor %s'%(w,K[0],np.abs(y-np.polyval(K,q[:,3])).max(),f[-1] if f else '-'))
print(n,*o,sep='\n  ')
