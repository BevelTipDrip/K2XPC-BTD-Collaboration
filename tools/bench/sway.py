# sway.py NAME 0|1|new [ENV=VALUE ...]: WEAPON SWAY ORIGINAL (0), REDUCED (1) or as at the first start (new) at the Corinth Sands checkpoint: steady turns left, right, up and down with the mouse, then walking to the side.
# KZ_SWAY_LOG gives the springs; the pictures in shots/ show the gun. Prints the largest swing of each stretch. PAD=1: the same turns with a controller's stick.
import os,sys,time,subprocess,shutil,re,glob
import numpy as np
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
name=sys.argv[1]; sway=sys.argv[2]; del sys.argv[2]; r='build/runs/'+name; shutil.rmtree(r,ignore_errors=True); os.makedirs(r+'/shots'); os.makedirs(r+'/userdata')
S=os.environ.get('SAVE','build/runs/usr'); shutil.copytree(S+'/userdata/dev_hdd0',r+'/userdata/dev_hdd0'); [shutil.copy(x,r+'/userdata') for x in glob.glob(S+'/*.txt')] # SAVE: another save, with its settings
cache=os.environ.get('CACHE','build/cache_svc')
env=dict(os.environ,KZ_FAST_START='1',KZ_GPU_CACHE=cache,KZ_HEIGHT=os.environ.get('H','1440'),KZ_FPS=os.environ.get('FPS','240'),KZ_NO_WINDOW='1',KZ_MUTE='1',KZ_FRAMES=r+'/frames.ft',
         KZ_KBM_LIVE=r+'/kbm.txt',KZ_KBM_LOG='1',KZ_LOG_TIME='1',KZ_SHOT=os.environ.get('SHOT','0'),KZ_SHOT_DIR=r+'/shots')
sway=='new' or open(r+'/userdata/controls.txt','w').write('weapon_sway_reduced %s\n'%sway); env['KZ_SWAY_LOG']='1' # new: no controls.txt, as at the first start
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
time.sleep(1.5); W=os.environ.get('WEAPON'); W and (tap(W,2.5)); AIM=os.environ.get('AIM','').strip(); AIM and (put(AIM),time.sleep(1.2))
marks=[]
def mark(w): marks.append((w,len(text())))
mark('still'); time.sleep(float(os.environ.get('STILL','.7')))
for w,k in (('turn right','look/3000/0'),('turn left','look/-3000/0'),('look up','look/0/-1200'),('look down','look/0/1200')): # a fast flick of the hand, then nothing
    mark(w); put(AIM+' '+k); time.sleep(.3); put(AIM); time.sleep(1.2)
mark('strafe'); put(AIM+' d'); time.sleep(.6); put(AIM); time.sleep(1.2)
mark('end')
np.save(r+'/marks.npy',np.array([m[1] for m in marks])); put('quit')
try: p.wait(20)
except subprocess.TimeoutExpired: p.kill()
L=text(); Q=[(m[0],[float(x) for x in m[1:]]) for m in re.findall(r'gun (\w+) cam \w+ (\S+) view (\S+) (\S+) turned (\S+) (\S+) at (\S+) (\S+) (\S+)',L[marks[0][1]:marks[1][1]])]
hand=min({g for g,_ in Q},key=lambda g:abs(np.median([v[3:5] for h,v in Q if h==g],axis=0)).sum()) # the one in the hand; others hang at the soldier
G=lambda a,b: np.array([[float(x) for x in m] for m in re.findall(r'gun '+hand+r' cam \w+ (\S+) view (\S+) (\S+) turned (\S+) (\S+) at (\S+) (\S+) (\S+)',L[a:b])])
q=G(marks[0][1],marks[1][1]); rest=np.median(q[:,3:],axis=0); print('%s at rest: %s, wanders by %s'%(name,rest.round(2),(q[:,3:].max(0)-q[:,3:].min(0)).round(3)))
for (w,a),(_,b) in zip(marks[1:5],marks[2:6]):
    q=G(a,b); v=np.hypot(np.diff(np.unwrap(np.radians(q[:,1]))),np.diff(np.radians(q[:,2])))*57.3; m=np.where(v>.02)[0]; stop=m[-1]+1 if len(m) else 0; d=q[:,3:]-rest; ang=np.hypot(d[:,0],d[:,1]); pos=np.linalg.norm(d[:,2:],axis=1); after=slice(stop,None)
    late=[q[i,0]-q[stop,0] for i in range(stop,len(q)) if ang[i]>.15 or pos[i]>.1]
    print('%-6s %-11s turned %5.1f deg; while turning the gun is off by up to %5.2f deg %5.2f cm; after the view stops by %5.2f deg %5.2f cm, for %.2f s'%(name,w,abs(q[stop,1]-q[0,1])+abs(q[stop,2]-q[0,2]),ang[:stop+1].max(),pos[:stop+1].max(),ang[after].max(),pos[after].max(),late[-1] if late else 0))
