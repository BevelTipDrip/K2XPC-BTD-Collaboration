# adsrate.py NAME SAVE: (AIM=0: from the hip, no R3) aims with R3 and holds the right stick at several deflections, 2.5 s each, three times; prints how far the view turned over the time held. Start as in sands.py.
# (sands.py: the Corinth Sands benchmark. A windowless, muted run from the checkpoint: the landing scene is skipped, then
# the opening view of the whole beach (about 1,900 draws): 8 s still, 8 s of slow turns with the mouse, 8 s of fire, 8 s of walking.
# Steps follow the log, not the clock. Prints the frame times of those 32 s. H (height, 1440), FPS (limit, 240), EXE from the environment.
import os,sys,time,subprocess,shutil,re,glob
import numpy as np
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
name=sys.argv[1]; r='build/runs/'+name; shutil.rmtree(r,ignore_errors=True); os.makedirs(r+'/shots'); os.makedirs(r+'/userdata')
S=sys.argv[2] if len(sys.argv)>2 and not '=' in sys.argv[2] else os.environ.get('SAVE','build/runs/usr'); shutil.copytree(S+'/userdata/dev_hdd0',r+'/userdata/dev_hdd0'); [shutil.copy(x,r+'/userdata') for x in glob.glob(S+'/*.txt')] # SAVE: another save, with its settings
cache=os.environ.get('CACHE','build/cache_svc')
env=dict(os.environ,KZ_FAST_START='1',KZ_GPU_CACHE=cache,KZ_HEIGHT=os.environ.get('H','1440'),KZ_FPS=os.environ.get('FPS','240'),KZ_NO_WINDOW='1',KZ_MUTE='1',KZ_FRAMES=r+'/frames.ft',
         KZ_KBM_LIVE=r+'/kbm.txt',KZ_PAD_LIVE=r+'/pad.txt',KZ_LATENCY='1',KZ_KBM_LOG='1',KZ_LOG_TIME='1',KZ_SHOT=os.environ.get('SHOT','0'),KZ_SHOT_DIR=r+'/shots')
marks={}
for a in [x for x in sys.argv[2:] if '=' in x]: k,v=a.split('=',1); env[k]=v
open(r+'/kbm.txt','w').close(); open(r+'/pad.txt','w').close(); log=open(r+'/log.txt','wb')
p=subprocess.Popen([os.path.abspath(os.environ.get('EXE','build/svc/kz2.exe')),'../BCES00081/USRDIR/EBOOT.elf',r+'/userdata'],stdout=log,stderr=log,env=env); t0=time.time()
text=lambda:open(r+'/log.txt',errors='ignore').read()
def put(s):
    for _ in range(100):
        try: open(r+'/kbm.txt','w').write(s); return
        except OSError: time.sleep(.005)
def hold(w,s): put(w); time.sleep(s); put('')
def tap(w,after): hold(w,.15); time.sleep(after)
def wait(s,limit):
    t=time.time()
    while time.time()-t<limit:
        if p.poll() is not None: print(name,'ended early:',re.findall('FATAL.*',text())[:1]); sys.exit(1)
        if s in text(): return True
        time.sleep(.1)
    return False
def fail(w): p.kill(); print(name,'stuck:',w); sys.exit(1)
wait('lets the film be skipped',60) or fail('intro'); time.sleep(.5)
tap('escape',.7); tap('enter',1.5)
for _ in range(12):                                             # title, main menu, CAMPAIGN, CONTINUE: until the level loads
    tap('enter',1.4)
    if 'CHECKPNT.DAT, 501008' in text() or re.search('a cut scene',text()): break
wait('a cut scene',90) or fail('loading'); time.sleep(1.5)
for _ in range(8):
    tap('enter',.8)
    if 'kbm: play' in text(): break
else: fail('landing scene')
pgo=env.get('KZ_PGO_OUT')
if pgo: [os.path.exists(pgo+x) and os.remove(pgo+x) for x in('','.start','.stop')]; open(pgo+'.start','w').close() # counts for profile-guided optimisation (pgo.sh)
def pad(w):
    for _ in range(100):
        try: open(r+'/pad.txt','w').write(w); return
        except OSError: time.sleep(.005)
time.sleep(3); holds=[]; aim=os.environ.get('AIM','1')!='0'
for rx in (175,190,210,235,255):
    for k in range(3):
        if aim: pad('r3'); time.sleep(.15); pad('')
        time.sleep(1.3)
        t=time.perf_counter_ns(); pad('rx/%d'%rx); time.sleep(2.5); pad(''); holds.append((rx,t)); time.sleep(.6)
        if aim: pad('r3'); time.sleep(.15); pad('')
        time.sleep(.8)
        pad('rx/50'); time.sleep(.2*(1 if rx<200 else 2)); pad(''); time.sleep(.8)   # back somewhat, so that the view does not run into the same place
put('quit')
try: p.wait(20)
except subprocess.TimeoutExpired: p.kill()
C=[(int(m[1])*100,float(m[2])) for l in open(r+'/log.txt',errors='ignore') for m in [re.search(r'lat cam (\d+) (\S+)',l)] if m]
if not C: print(name,'no camera times'); sys.exit(1)
ct=np.array([c for c,_ in C],float); cy=np.unwrap(np.radians([y for _,y in C]))*57.29578
print('%-10s rx  degrees after 0.1 0.2 0.35 0.5 0.75 1 1.5 2 2.5 s'%name)
for rx in sorted(set(h[0] for h in holds)):
    rows=[[np.interp(t+x*1e9,ct,cy)-np.interp(t,ct,cy) for x in (0.1,0.2,0.35,0.5,0.75,1,1.5,2,2.5)] for q,t in holds if q==rx]
    print('           %3d  '%rx+' '.join('%6.2f'%v for v in np.median(np.array(rows),axis=0)))
