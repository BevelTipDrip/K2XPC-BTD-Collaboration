# sands.py NAME [ENV=VALUE ...]: the Corinth Sands benchmark. A windowless, muted run from the checkpoint: the landing scene is skipped, then
# the opening view of the whole beach (about 1,900 draws): 8 s still, 8 s of slow turns with the mouse, 8 s of fire, 8 s of walking.
# Steps follow the log, not the clock. Prints the frame times of those 32 s. H (height, 1440), FPS (limit, 240), EXE from the environment.
import os,sys,time,subprocess,shutil,re,glob
import numpy as np
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
name=sys.argv[1]; r='build/runs/'+name; shutil.rmtree(r,ignore_errors=True); os.makedirs(r+'/shots'); os.makedirs(r+'/userdata')
S=os.environ.get('SAVE','build/runs/usr'); shutil.copytree(S+'/userdata/dev_hdd0',r+'/userdata/dev_hdd0'); [shutil.copy(x,r+'/userdata') for x in glob.glob(S+'/*.txt')] # SAVE: another save, with its settings
cache=os.environ.get('CACHE','build/cache_svc')
env=dict(os.environ,KZ_FAST_START='1',KZ_GPU_CACHE=cache,KZ_HEIGHT=os.environ.get('H','1440'),KZ_FPS=os.environ.get('FPS','240'),KZ_NO_WINDOW='1',KZ_MUTE='1',KZ_FRAMES=r+'/frames.ft',
         KZ_KBM_LIVE=r+'/kbm.txt',KZ_KBM_LOG='1',KZ_LOG_TIME='1',KZ_SHOT=os.environ.get('SHOT','0'),KZ_SHOT_DIR=r+'/shots')
marks={}
import ctypes
def cpu(): # processor time the game has used so far, all threads, in ms
    t=[ctypes.c_uint64() for _ in range(4)]; ctypes.windll.kernel32.GetProcessTimes(int(p._handle),*[ctypes.byref(x) for x in t]); return (t[2].value+t[3].value)/1e4
for a in sys.argv[2:]: k,v=a.split('=',1); env[k]=v
open(r+'/kbm.txt','w').close(); log=open(r+'/log.txt','wb')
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
time.sleep(3); go=env.get('KZ_TIMELINE','')
if '/' in go: open(go,'w').close() # KZ_TIMELINE=build/runs/NAME/go: recorded from the start of the measured part
b=time.time(); qb=time.perf_counter_ns(); c0=cpu()
time.sleep(8)
for k in range(4): hold('look/%d/0'%(400 if k%2==0 else -400),2)
for k in range(4): hold('mouse1',1.2); time.sleep(.8)
hold('w',2.2); hold('look/-500/0',1); hold('s',2.2); hold('look/500/0',1); time.sleep(1.6)
e=time.time(); qe=time.perf_counter_ns(); c1=cpu(); marks=(b-t0,e-t0)
if pgo: open(pgo+'.stop','w').close(); wait('pgo: written',120) or print('no counts written')
put('quit')
try: p.wait(20)
except subprocess.TimeoutExpired: p.kill()
t=np.fromfile(r+'/frames.ft',dtype='<u8')/1e6; s0=qb/1e6 # both are the performance counter in nanoseconds
q=t[(t>=s0)&(t<=qe/1e6)]; d=np.diff(q)
print('%-12s %6.1f fps  mean %.2f  median %.2f  95%% %.2f  99%% %.2f  longest %.1f ms   1%% low %.0f fps   [%s]  cpu %.1f ms'%(name,1000/d.mean(),d.mean(),np.median(d),*np.percentile(d,[95,99]),d.max(),1000/np.sort(d)[-max(1,len(d)//100):].mean(),
  ' '.join('%.0f'%(1000/np.diff(q[(q>=s0+k*8000)&(q<s0+k*8000+8000)]).mean()) for k in range(4)),(c1-c0)/len(d)))
open(r+'/window.txt','w').write('%f %f %d\n'%(marks[0],marks[1],np.searchsorted(t,s0)))
