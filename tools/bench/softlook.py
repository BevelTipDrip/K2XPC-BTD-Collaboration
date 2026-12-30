# softlook.py NAME "4096 4097" [TURNS] [COUNTS]: beside a run of begin.sh with KZ_SET_LIVE=build/runs/NAME/set.txt: in TURNS directions a picture for each value of SHADOW QUALITY (shots/live_N.bmp), then ends the game
import sys,time,os
name,V=sys.argv[1],sys.argv[2].split(); T=int(sys.argv[3]) if len(sys.argv)>3 else 4; C=sys.argv[4] if len(sys.argv)>4 else '1800'; r='build/runs/'+name
def put(f,s):
    open(r+f+'.n','w').write(s)
    for _ in range(100):
        try: os.replace(r+f+'.n',r+f); return
        except OSError: time.sleep(.01)
time.sleep(float(os.environ.get('LATER','0')))
put('/lua.txt','GetPlayer():SetInvulnerable(true) return "ready"\n'); time.sleep(1.5); n=0
for t in range(T):
    for v in V:
        n+=1; put('/set.txt','shadows %s\n'%v); time.sleep(.5 if t else 1.2); put('/set.txt','shadows %s\nshot %d\n'%(v,n)); q=time.time()
        while not os.path.exists(r+'/shots/live_%d.bmp'%n) and time.time()-q<4: time.sleep(.03)
        time.sleep(.2)
    put('/kbm.txt','look/%s/0'%C); time.sleep(1); put('/kbm.txt',''); time.sleep(.5)
put('/kbm.txt','quit')
