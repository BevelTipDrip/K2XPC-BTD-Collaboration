# pausemenu.py NAME 0|1: the pause menu in Corinth Sands, steered with STEPS as in menucursor.py; pictures in build/runs/NAME.png, the time each move took on the screen.
import os,sys,time,subprocess,shutil,re,glob
import numpy as np
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
name=sys.argv[1]; sway=sys.argv[2]; del sys.argv[2]; r='build/runs/'+name; shutil.rmtree(r,ignore_errors=True); os.makedirs(r+'/shots'); os.makedirs(r+'/userdata')
S=os.environ.get('SAVE','build/runs/usr'); shutil.copytree(S+'/userdata/dev_hdd0',r+'/userdata/dev_hdd0'); [shutil.copy(x,r+'/userdata') for x in glob.glob(S+'/*.txt')] # SAVE: another save, with its settings
cache=os.environ.get('CACHE','build/cache_svc')
env=dict(os.environ,KZ_FAST_START='1',KZ_GPU_CACHE=cache,KZ_HEIGHT=os.environ.get('H','1440'),KZ_FPS=os.environ.get('FPS','240'),KZ_NO_WINDOW='1',KZ_MUTE='1',KZ_FRAMES=r+'/frames.ft',
         KZ_KBM_LIVE=r+'/kbm.txt',KZ_KBM_LOG='1',KZ_LOG_TIME='1',KZ_SHOT=os.environ.get('SHOT','0'),KZ_SHOT_DIR=r+'/shots')
open(r+'/userdata/controls.txt','w').write('weapon_sway_reduced %s\n'%sway); env['KZ_SWAY_LOG']='1'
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
time.sleep(1); tap('escape',1.2)
from PIL import Image
P=[]; last='.'
def pic():
    f=sorted(glob.glob(r+'/shots/[0-9]*.bmp')); P.append(Image.open(f[-2]).convert('RGB').resize((640,360))); [os.remove(x) for x in f[:-8]]
pic()
for st in os.environ['STEPS'].split():
    w,_,a=st.partition('~')
    if ',' in w: last='cursor/'+w.replace(',','/'); n=text().count('menu: chosen'); put(last)
    elif w=='c': put(last+' mouse1'); time.sleep(.1); put(last)
    else: put(w); time.sleep(.12); put('')
    time.sleep(float(a or .5)); pic()
    if ',' in w: m=re.findall(r'menu: chosen (\d+) ms',text()); print(w,m[-1]+' ms' if len(m)>n else 'nothing chosen')
o=Image.new('RGB',(640*3,360*-(-len(P)//3)))
for i,x in enumerate(P): o.paste(x,(640*(i%3),360*(i//3)))
o.save('build/runs/%s.png'%name)
put('quit')
try: p.wait(20)
except subprocess.TimeoutExpired: p.kill()
