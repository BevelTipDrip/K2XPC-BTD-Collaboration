# skirmish.py NAME [ENV=VALUE ..]: a bot match (SKIRMISH) from the main menu, windowless; STEPS as in menucursor.py go on from the pregame lobby. NAME.png shows every step. KZ_ASPECT=3 for 21:9
import os,sys,time,subprocess,shutil,re,glob
from PIL import Image
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
name=sys.argv[1]; r='build/runs/'+name; shutil.rmtree(r,ignore_errors=True); os.makedirs(r+'/shots'); os.makedirs(r+'/userdata'); shutil.copytree('build/runs/usr/userdata/dev_hdd0',r+'/userdata/dev_hdd0')
env=dict(os.environ,KZ_GPU_CACHE='build/cache_svc',KZ_HEIGHT='720',KZ_FPS=os.environ.get('FPS','120'),KZ_NO_WINDOW='1',KZ_MUTE='1',KZ_KBM_LIVE=r+'/kbm.txt',KZ_KBM_LOG='1',KZ_LOG_TIME='1',KZ_SHOT='6',KZ_SHOT_DIR=r+'/shots')
open(r+'/userdata/port_settings.txt','w').write(os.environ['SETTINGS'].replace(';','\n')+'\n') if os.environ.get('SETTINGS') else None # "cut_fps 30"
open(r+'/kbm.txt','w').close(); [env.__setitem__(*a.split('=',1)) for a in sys.argv[2:]]; p=subprocess.Popen([os.path.abspath(os.environ.get('EXE','build/svc/kz2.exe')),'../BCES00081/USRDIR/EBOOT.elf',r+'/userdata'],stdout=open(r+'/log.txt','wb'),stderr=subprocess.STDOUT,env=env)
text=lambda:open(r+'/log.txt',errors='ignore').read()
def put(s):
    for _ in range(100):
        try: open(r+'/kbm.txt','w').write(s); return
        except OSError: time.sleep(.005)
def wait(s,l):
    t=time.time()
    while time.time()-t<l:
        if p.poll() is not None: print('ended early',re.findall('FATAL.*',text())[:1]); sys.exit(1)
        if s in text(): return
        time.sleep(.05)
    print('never:',s)
P=[]
def pic():
    f=sorted(glob.glob(r+'/shots/[0-9]*.bmp')); P.append(Image.open(f[-2]).convert('RGB').resize((640,360))); [os.remove(x) for x in f[:-8]]
try:
    wait('lets the film be skipped',60); put('escape'); time.sleep(.15); put(''); time.sleep(.5); put('enter'); time.sleep(.15); put(''); wait('movie: closed',10); time.sleep(1.5); put('enter'); time.sleep(.15); put(''); time.sleep(2.5)
    def key(w,a): put(w); time.sleep(.12); put(''); time.sleep(a)
    put('cursor/300/282'); time.sleep(.6); key('enter',1.5); key('enter',1)
    t=time.time()
    while time.time()-t<25 and 'mp_level' not in text()[-200000:]: time.sleep(.3)
    time.sleep(float(os.environ.get('LOAD','9'))); pic()
    if os.environ.get('STEPS'): # more moves and clicks: 'x,y' moves there, 'c' clicks, a word is a key; ~s waits. Each gives a picture
        P=[]
        for st in os.environ['STEPS'].split():
            w,_,a=st.partition('~')
            if ',' in w: last='cursor/'+w.replace(',','/'); put(last)
            elif w=='c': put(last+' mouse1'); time.sleep(.1); put(last)
            elif '*' in w: k,_,d=w.partition('*'); put(k.replace('+',' ')); time.sleep(float(d)); put('') # word+word*s: held for s
            else: put(w); time.sleep(.12); put('')
            time.sleep(float(a or .5)); pic()
finally:
    put('quit'); time.sleep(.3)
    try: p.wait(12)
    except subprocess.TimeoutExpired: p.kill()
o=Image.new('RGB',(640*4,360*-(-len(P)//4)))
for i,x in enumerate(P): o.paste(x,(640*(i%4),360*(i//4)))
o.save('build/runs/%s.png'%name)
