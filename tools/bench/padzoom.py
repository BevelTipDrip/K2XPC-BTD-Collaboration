# padzoom.py NAME [tap]: beside a Skirmish run with the sniper rifle (skirrules.py, KZ_PAD_LIVE=build/runs/NAME/pad.txt, KZ_LATENCY=1, KZ_ZOOM_LOG=1): degrees a second of the stick at its end and of a controller turned at 40 degrees a second,
# from the hip and through both zooms. Aims with R3: held, or with "tap" pressed once (the game's own controls)
import sys,time,re,numpy as np
n=sys.argv[1]; tap='tap' in sys.argv; r='build/runs/%s/'%n; L=lambda:open(r+'log.txt',errors='ignore').read()
def put(s):
    for _ in range(200):
        try: open(r+'pad.txt','w').write(s); return
        except OSError: time.sleep(.005)
t=time.time(); time.sleep(5)
while time.time()-t<100 and 'the player enters with' not in L(): time.sleep(.2)
time.sleep(2); H='' if tap else 'r3 '; m=[]
def turns(w):
    for k,x,d in (('stick','rx/255',1.8),('gyro','gx/40',1.2)): put(H*(w!='hip' and w!='hip again')+x); a=len(L()); time.sleep(d); m.append((w+' '+k,a,len(L()),.5 if k=='gyro' else .8)); put(H*(w[:3]!='hip')); time.sleep(.35)
put('l3'); time.sleep(.1); put(''); time.sleep(.3); turns('hip'); put('r3'); time.sleep(.15); put(H); time.sleep(1.1); turns('scope'); put(H+'up'); time.sleep(.12); put(H); time.sleep(.9); turns('scope 2'); put('r3' if tap else ''); time.sleep(.15); put(''); time.sleep(1); turns('hip again')
T=L(); F=re.compile(r'lat view (\d+) (\S+)'); o=[]; hip={}
for w,a,b,skip in m:
    q=np.array([[float(x) for x in g] for g in F.findall(T[a:b])]); f=re.findall(r'zoom: .*factor (\S+)',T[:b]); s=re.findall(r'controller: sights factor (\S+)',T[:b])
    if len(q)<8: o.append(w+' no frames'); continue
    y=np.degrees(np.unwrap(np.radians(q[:,1]))); t=(q[:,0]-q[0,0])/1e7; k=t>skip; v=abs(np.polyfit(t[k],y[k],1)[0]); d=w.split()[-1]; hip.setdefault(d,v)
    o.append('%-16s %8.3f degrees a second, %.4f of the hip; the picture asks %s, in use %s'%(w,v,v/hip[d],f[-1] if f else '-',s[-1] if s else '-'))
print(n,*o,sep='\n  ')
