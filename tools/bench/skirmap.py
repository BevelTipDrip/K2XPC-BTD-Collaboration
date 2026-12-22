# skirmap.py NAME [ENV=VALUE ..]: starts the game windowless, opens SKIRMISH and stops at its setup page (map, bots ..), leaving the game running for nav.py, steer.py, kbm.txt; "quit" in kbm.txt ends it.
# Map packs: KZ_DLC_1=file .. KZ_DLC_3=file. LIFE: seconds until it is ended anyway (300). SHOT: every nth picture (6). FPS (60), H (720), EXE as in section.py.
import os,sys,time,subprocess,shutil,glob
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
name=sys.argv[1]; r='build/runs/'+name; shutil.rmtree(r,ignore_errors=True); os.makedirs(r+'/shots'); os.makedirs(r+'/userdata'); shutil.copytree(os.environ.get('SAVE','build/runs/usr/userdata')+'/dev_hdd0',r+'/userdata/dev_hdd0')
env=dict(os.environ,KZ_GPU_CACHE='build/cache_svc',KZ_HEIGHT=os.environ.get('H','720'),KZ_FPS=os.environ.get('FPS','60'),KZ_NO_WINDOW='1',KZ_MUTE='1',KZ_KBM_LIVE=r+'/kbm.txt',KZ_KBM_LOG='1',KZ_LOG_TIME='1',KZ_SHOT=os.environ.get('SHOT','6'),KZ_SHOT_DIR=r+'/shots')
for a in sys.argv[2:]: k,v=a.split('=',1); env[k]=v
open(r+'/kbm.txt','w').close(); p=subprocess.Popen([os.path.abspath(os.environ.get('EXE','build/svc/kz2.exe')),'../BCES00081/USRDIR/EBOOT.elf',r+'/userdata'],stdout=open(r+'/log.txt','wb'),stderr=subprocess.STDOUT,env=env); t0=time.time()
text=lambda:open(r+'/log.txt',errors='ignore').read()
def put(s):
    for _ in range(100):
        try: open(r+'/kbm.txt','w').write(s); return
        except OSError: time.sleep(.005)
def key(w,a): put(w); time.sleep(.13); put(''); time.sleep(a)
def wait(s,l):
    t=time.time()
    while time.time()-t<l:
        if p.poll() is not None: print(name,'ended early'); sys.exit(1)
        if s in text(): return
        time.sleep(.05)
    print(name,'never:',s); p.kill(); sys.exit(1)
wait('lets the film be skipped',60); key('escape',.5); key('enter',0); wait('movie: closed',10); time.sleep(1.5); key('enter',2.5)
put('cursor/300/282'); time.sleep(.6); key('enter',2); print(name,'at the setup page after %.0f s'%(time.time()-t0)); sys.stdout.flush()
end=time.time()+float(os.environ.get('LIFE','300'))
while time.time()<end and p.poll() is None:
    time.sleep(.5); f=sorted(glob.glob(r+'/shots/[0-9]*.bmp'))
    if not os.environ.get('KEEP'): [os.remove(x) for x in f[:-40]]
if p.poll() is None: put('quit'); time.sleep(8); p.poll() is None and p.kill()
