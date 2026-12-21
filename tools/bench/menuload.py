# menuload.py NAME [ENV=VALUE ...]: from the start of the program to the main menu, as a player goes there: the film is skipped as soon as it can be, ENTER at the title screen.
# Prints when each stage was reached (seconds); then moves the cursor over the entries and prints how long each took to be selected. EXE, SAVE, FPS, H as in sands.py; KEEP=1 leaves the run folder.
import os,sys,time,subprocess,shutil,re,glob
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
name=sys.argv[1]; r='build/runs/'+name; shutil.rmtree(r,ignore_errors=True); os.makedirs(r+'/shots'); os.makedirs(r+'/userdata')
S=os.environ.get('SAVE','build/runs/usr'); shutil.copytree(S+'/userdata/dev_hdd0',r+'/userdata/dev_hdd0'); [shutil.copy(x,r+'/userdata') for x in glob.glob(S+'/*.txt')]
if os.environ.get('HDD1'): shutil.copytree(os.environ['HDD1'],r+'/userdata/dev_hdd1')
env=dict(os.environ,KZ_GPU_CACHE='build/cache_svc',KZ_HEIGHT=os.environ.get('H','1440'),KZ_FPS=os.environ.get('FPS','120'),KZ_NO_WINDOW='1',KZ_MUTE='1',KZ_KBM_LIVE=r+'/kbm.txt',KZ_KBM_LOG='1',KZ_LOG_TIME='1',KZ_SHOT=os.environ.get('SHOT','0'),KZ_SHOT_DIR=r+'/shots')
for a in sys.argv[2:]: k,v=a.split('=',1); env[k]=v
open(r+'/kbm.txt','w').close(); log=open(r+'/log.txt','wb'); t0=time.time()
p=subprocess.Popen([os.path.abspath(os.environ.get('EXE','build/svc/kz2.exe')),'../BCES00081/USRDIR/EBOOT.elf',r+'/userdata'],stdout=log,stderr=log,env=env)
text=lambda:open(r+'/log.txt',errors='ignore').read()
def put(s):
    for _ in range(100):
        try: open(r+'/kbm.txt','w').write(s); return
        except OSError: time.sleep(.005)
def tap(w,after): put(w); time.sleep(.12); put(''); time.sleep(after)
def wait(s,limit,after=0):
    t=time.time()
    while time.time()-t<limit:
        if p.poll() is not None: print(name,'ended early',re.findall('FATAL.*',text())[:1]); sys.exit(1)
        if s in text()[after:]: return True
        time.sleep(.02)
    return False
at=lambda w: print('%-10s %6.2f s  %s'%(name,time.time()-t0,w),flush=True)
wait('lets the film be skipped',60) or print('no film'); at('film can be skipped')
tap('escape',.3); tap('enter',.5); at('skip pressed')
import numpy as np
from PIL import Image
def last(): # the newest finished picture, small
    for f in sorted(glob.glob(r+'/shots/[0-9]*.bmp'))[::-1][1:3]:
        try: return Image.open(f).convert('RGB').resize((640,360)),os.path.basename(f)
        except OSError: pass
wait('movie: closed',30); at('film closed'); film=time.time()
pics=[]
def look(w): time.sleep(.3); x=last(); x and pics.append(x[0])
def entries(): return text().count('menu: cursor')
for i in range(int(os.environ.get('LOOKS','14'))): # what is on the screen, every half second; ENTER at the title when it is there
    look(''); 
    if i in (2,3,4,5): tap('enter',.0)
    time.sleep(.4)
at('looked')
put('quit')
try: p.wait(15)
except subprocess.TimeoutExpired: p.kill()
w=4; o=Image.new('RGB',(480*w,270*-(-len(pics)//w)))
for i,x in enumerate(pics): o.paste(x.resize((480,270)),(480*(i%w),270*(i//w)))
o.save('build/runs/%s.png'%name)
