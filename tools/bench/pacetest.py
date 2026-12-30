# pacetest.py NAME PACING [ENV=VALUE ..]: how even the frames are under several limits, in a real window, from a copy of a save (SAVE), standing or turning evenly (TURN=look/200/0).
# PHASES: "FPS:CAP ..", CAP a frame limit from outside (vk.cpp, KZ_TEST_CAP; 0 none, b: it waits after the present; 0_2_27: none, a present takes 2 ms, a picture 27 on the graphics card). H, W: size; SECS: length of a phase; SET: more settings "a b;c d". Prints evenness.py per phase.
import os,sys,time,subprocess,evenness
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..')); E=os.environ.get
n,pacing=sys.argv[1:3]; r='build/runs/'+n; phases=E('PHASES','60:0 120:0 120:60 -1:72b').split(); secs=float(E('SECS','6'))
for x in ('stop','start','pace'):
    if os.path.exists(r+'.'+x): os.remove(r+'.'+x)
def put(f,s):
    for _ in range(200):
        try: open(f,'w').write(s); return
        except OSError: time.sleep(.005)
others=lambda:max(0,subprocess.run('tasklist',capture_output=True,text=True,errors='ignore').stdout.lower().count('kz2.exe')) + (2 if 'rsxreplay' in subprocess.run('tasklist',capture_output=True,text=True,errors='ignore').stdout.lower() else 0) # another game on the same PC spoils the numbers
t0=time.time()
while others() and time.time()-t0<30: time.sleep(1)
put(r+'.cap','0'); put(r+'.live','')
env=dict(os.environ,CONTINUE='1',SAVE=E('SAVE','build/runs/usave'),H=E('H','720'),FPS='',LIFE=E('LIFE','150'),SETTINGS='fps %s;display %s;%s'%(phases[0].split(':')[0],E('DISPLAY_MODE','0'),E('SET','msaa 2')))
p=subprocess.Popen([sys.executable,'tools/bench/section.py',n,'0','0','KZ_NO_WINDOW=0','KZ_DISPLAY_SYNC='+E('SYNC','1'),'KZ_SHOT_STOP='+r+'.stop','KZ_PACING='+pacing,'KZ_PACE_LOG='+r+'.pace','KZ_TEST_CAP='+r+'.cap','KZ_SET_LIVE='+r+'.live']+sys.argv[3:],stdout=open(r+'.start','w'),stderr=subprocess.STDOUT,env=env)
t0=time.time()
while 'playing at' not in open(r+'.start').read():
    if p.poll() is not None or time.time()-t0>60: print('no start:',open(r+'.start').read()); sys.exit(1)
    time.sleep(.1)
put(r+'.stop',''); time.sleep(1.5)
import threading; seen=[0]
def look():
    while True:
        if others()>1: seen[0]+=1
        time.sleep(.7)
threading.Thread(target=look,daemon=True).start()
for x in phases:
    f,c=x.split(':'); put(r+'.live','fps '+f); put(r+'.cap',c.replace('_',' ')); time.sleep(float(E('SETTLE','3')))
    for again in range(4): # a phase during which another game ran is done again
        while others()>1 and p.poll() is None: time.sleep(.5)
        time.sleep(1); seen[0]=0; a=time.perf_counter_ns()
        if E('TURN'):
            while time.perf_counter_ns()-a<secs*1e9: put(r+'/kbm.txt',E('TURN')); time.sleep(.5)
        else: time.sleep(secs)
        b=time.perf_counter_ns()
        if E('TURN'): put(r+'/kbm.txt','')
        if not seen[0]: break
    time.sleep(.7); print('== fps %s%s, limit from outside %s'%(f,'  (ANOTHER GAME WAS RUNNING)' if seen[0] else '',c)); evenness.report(r+'.pace',a,b); sys.stdout.flush()
put(r+'/kbm.txt','quit'); time.sleep(1.5)
t=open(r+'/log.txt',errors='ignore').read()
for l in t.split('\n'):
    if 'pacing:' in l or 'FATAL' in l or 'ERROR' in l: print(l[:200])
if p.poll() is None:
    try: p.wait(10)
    except subprocess.TimeoutExpired: print('the game is still running, pid',open(r+'/pid.txt').read())
