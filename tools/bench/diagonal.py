# diagonal.py NAME [ENV=VALUE ...] (DELAY=0 REDUCED, 1 ORIGINAL; AIM=1 aimed): the right stick pushed at several angles and lengths, and how fast the view turns sideways and up, as parts of the top speeds. Start as in sands.py.
import math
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
open(r+'/userdata/port_settings.txt','a').write('input_delay %s\n'%os.environ.get('DELAY','0')); open(r+'/kbm.txt','w').close(); open(r+'/pad.txt','w').close(); log=open(r+'/log.txt','wb')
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
time.sleep(3); holds=[]; aim=os.environ.get('AIM','0')!='0' # AIM=1: down the sights (R3)
if aim: pad('r3'); time.sleep(.15); pad(''); time.sleep(1.5)
def push(l,a): # length and angle (0 right, 90 up) on a round stick
    return 'rx/%d ry/%d'%(round(128+127*l*math.cos(math.radians(a))),round(128-127*l*math.sin(math.radians(a))))
for l,a in ((1,0),(1,90),(1,15),(1,30),(1,45),(1,60),(1,75),(.8,0),(.8,45),(.6,0),(.6,45)):
    for s in (0,180):
        t=time.perf_counter_ns(); pad(push(l,a+s)); time.sleep(.85); pad(''); holds.append((l,a,t)); time.sleep(.55)
put('quit')
try: p.wait(20)
except subprocess.TimeoutExpired: p.kill()
# the player's camera as shown: its own object, the one of most lines
V=[(int(m[1])*100,float(m[2]),float(m[4]),m[3]) for l in open(r+'/log.txt',errors='ignore') for m in [re.search(r'lat view (\d+) (\S+) \d (\S+) \S+ (\S+)',l)] if m]
who=max(set(v[3] for v in V),key=[v[3] for v in V].count); C=[v for v in V if v[3]==who]
ct=np.array([c[0] for c in C],float); yaw=np.unwrap(np.radians([c[1] for c in C]))*57.29578; pit=np.array([c[2] for c in C])
def rate(t): # degrees a second between 0.55 and 0.8 s after the push; and how far after 0.1 .. 0.4 s
    a,b=t+.55e9,t+.8e9; return [abs(np.interp(b,ct,v)-np.interp(a,ct,v))/.25 for v in (yaw,pit)]+[abs(np.interp(t+x*1e9,ct,v)-np.interp(t,ct,v)) for v in (yaw,pit) for x in (.1,.2,.3,.4)]
R={}
for l,a,t in holds: R.setdefault((l,a),[]).append(rate(t))
R={k:np.mean(v,axis=0) for k,v in R.items()}; X=R[(1,0)][0]; Y=R[(1,90)][1]; print('%s: top speeds %.1f sideways, %.1f up, degrees a second; pitch %.0f to %.0f'%(name,X,Y,pit.min(),pit.max()))
for (l,a),v in R.items(): print('  push %3.0f %% at %2d degrees: sideways %.3f  up %.3f  together %.3f   sideways after .1 .2 .3 .4 s %s   up %s'%(l*100,a,v[0]/X,v[1]/Y,math.hypot(v[0]/X,v[1]/Y),' '.join('%5.1f'%x for x in v[2:6]),' '.join('%5.1f'%x for x in v[6:])))
S=[[float(x) for x in m.groups()] for l in open(r+'/log.txt',errors='ignore') for m in [re.search(r'stick: axes (\d+) (\d+), engine reads (\S+) (\S+), pad (\d+) (\d+), engine (\S+) (\S+), ours (\S+) (\S+)',l)] if m]
if S: q=np.array(S); print('  %d ticks: largest difference between the engine\'s answer and ours %.4f; axes %s; the stick as the engine reads it against the pad, largest difference %.4f'%(len(q),max(np.abs(np.abs(q[:,6:8])-np.abs(q[:,8:10])).max(axis=1)),sorted(set(map(tuple,q[:,:2].astype(int).tolist()))),np.abs(np.abs(q[:,2:4])-np.abs((q[:,4:6]-128)/127)).max(axis=1)[np.abs(q[:,4:6]-128).max(axis=1)>8].max()))
