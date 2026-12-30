# sunrec.py NAME "SECONDS SECONDS .." [COUNTS]: beside a run of begin.sh with KZ_SET_LIVE=build/runs/NAME/set.txt and KZ_BUGS=build/runs/NAME/rec: records a frame at each of these times (rsxreplay draws it again), turning a bit in between, then ends the game
import sys,time,os
name=sys.argv[1]; T=[float(x) for x in sys.argv[2].split()]; C=sys.argv[3] if len(sys.argv)>3 else '900'; r='build/runs/'+name
def put(f,s):
    open(r+f+'.n','w').write(s)
    for _ in range(100):
        try: os.replace(r+f+'.n',r+f); return
        except OSError: time.sleep(.01)
t0=time.time(); put('/lua.txt','GetPlayer():SetInvulnerable(true) return "ready"\n')
for n,t in enumerate(T):
    put('/kbm.txt','look/%s/0'%C); time.sleep(.5); put('/kbm.txt','')
    time.sleep(max(0,t-(time.time()-t0))); put('/set.txt','record %d\n'%(n+1)); time.sleep(1.5)
put('/kbm.txt','quit')
