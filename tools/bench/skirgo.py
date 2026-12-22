# skirgo.py RUN LEFTS [BOTS]: from the setup page (map ALL) picks the map LEFTS to the left, sets the bots, starts and spawns
import sys,time
r='build/runs/%s/'%sys.argv[1]
def put(s):
    for _ in range(100):
        try: open(r+'kbm.txt','w').write(s); return
        except OSError: time.sleep(.005)
def key(w,a=.3): put(w); time.sleep(.13); put(''); time.sleep(a)
def wait(s,l,frm=0):
    t=time.time()
    while time.time()-t<l:
        if s in open(r+'log.txt',errors='ignore').read()[frm:]: return
        time.sleep(.2)
    print('never',s)
for _ in range(int(sys.argv[2])): key('left')
key('down')
for _ in range(int(sys.argv[3]) if len(sys.argv)>3 else 11): key('right')
key('enter',12); key('enter',3); key('enter',5); key('enter',4); print('spawned')
