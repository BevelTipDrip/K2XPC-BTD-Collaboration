# roam.py RUN SECONDS SEED: walks about in a match like a careless player: forward with turns, jumps, shots, aiming; turns away when it stands still; respawns
import sys,time,re,random
r='build/runs/%s/'%sys.argv[1]; end=time.time()+float(sys.argv[2]); R=random.Random(int(sys.argv[3])); pos=None; still=0; turn=900; far=0; first=None
def put(s):
    for _ in range(100):
        try: open(r+'kbm.txt','w').write(s); return
        except OSError: time.sleep(.005)
def me():
    m=re.findall(r'\] me (\S+) (\S+) (\S+)',open(r+'log.txt',errors='ignore').read()); return [float(x) for x in m[-1]]
first=me()
while time.time()<end:
    p=me(); far=max(far,sum((a-b)**2 for a,b in zip(p,first))**.5)
    stuck=pos and sum((a-b)**2 for a,b in zip(p,pos))<1; pos=p; still=still+1 if stuck else 0
    if still>=3: put('enter'); time.sleep(.13); put(''); time.sleep(.4); put('space'); time.sleep(.13); put(''); time.sleep(.6); still=1; # dead, or in a corner
    if stuck: turn=turn if still>1 else R.choice([-900,900]); put('s look/%d/0'%turn); time.sleep(R.uniform(.5,1.1))
    else: put('w lshift look/%d/0'%R.randint(-200,200)); time.sleep(.2)
    put('w lshift'); time.sleep(R.uniform(.6,1.4))
    if R.random()<.3: put('w space'); time.sleep(.15)
    if R.random()<.3: put('w mouse1 look/%d/%d'%(R.randint(-150,150),R.randint(-20,20))); time.sleep(.6)
    if R.random()<.15: put('mouse2'); time.sleep(.8)
put(''); print(sys.argv[1],'roamed, farthest %.0f m from the start'%far)
