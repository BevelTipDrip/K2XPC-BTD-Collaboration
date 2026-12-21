# menucursor.py NAME: how long the menus take to select the entry under the cursor (KZ_KBM_LOG's "menu: chosen .. ms"), in the main menu's first list. EXE, FPS from the environment. NAME.png shows it.
import os,sys,time,subprocess,shutil,re,glob
from PIL import Image
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
name=sys.argv[1]; r='build/runs/'+name; shutil.rmtree(r,ignore_errors=True); os.makedirs(r+'/shots'); os.makedirs(r+'/userdata'); shutil.copytree('build/runs/usr/userdata/dev_hdd0',r+'/userdata/dev_hdd0')
env=dict(os.environ,KZ_GPU_CACHE='build/cache_svc',KZ_HEIGHT='720',KZ_FPS=os.environ.get('FPS','120'),KZ_NO_WINDOW='1',KZ_MUTE='1',KZ_KBM_LIVE=r+'/kbm.txt',KZ_KBM_LOG='1',KZ_LOG_TIME='1',KZ_SHOT='6',KZ_SHOT_DIR=r+'/shots')
open(r+'/kbm.txt','w').close(); p=subprocess.Popen([os.path.abspath(os.environ.get('EXE','build/svc/kz2.exe')),'../BCES00081/USRDIR/EBOOT.elf',r+'/userdata'],stdout=open(r+'/log.txt','wb'),stderr=subprocess.STDOUT,env=env)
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
    put('cursor/640/700'); time.sleep(.5); pic()
    X=float(os.environ.get('X','220')); Y=[float(v) for v in os.environ.get('Y','224,253,282,311,340,369,398,427').split(',')]
    n=len(re.findall('menu: chosen',text()))
    def go(i,label): # one move, however far
        a=text().count('menu: chosen'); t=time.time(); put('cursor/%g/%g'%(X,Y[i]))
        while time.time()-t<2 and text().count('menu: chosen')==a: time.sleep(.01)
        m=re.findall(r'menu: chosen (\d+) ms and (\d+) frames',text()); print('%-14s %s'%(label,'%4s ms %3s frames'%m[-1] if len(m)>a else 'not chosen')); time.sleep(.35)
    for a,l in ((0,'to the first'),(1,'one down'),(2,'one down'),(1,'one up'),(7,'six down'),(0,'seven up'),(4,'four down'),(3,'one up')): go(a,l); pic()
    # a sweep over all entries in half a second, then rest on the last
    a=text().count('menu: chosen'); t=time.time()
    for k in range(50): put('cursor/%g/%g'%(X,Y[0]+(Y[7]-Y[0])*k/49)); time.sleep(.01)
    e=time.time(); time.sleep(.8); print('sweep: chosen on the way %d'%(text().count('menu: chosen')-a)); pic()
    if os.environ.get('STEPS'): # more moves and clicks: 'x,y' moves there, 'c' clicks, a word is a key; ~s waits. Each gives a picture
        P=[]
        for st in os.environ['STEPS'].split():
            w,_,a=st.partition('~')
            if ',' in w: last='cursor/'+w.replace(',','/'); put(last)
            elif w=='c': put(last+' mouse1'); time.sleep(.1); put(last)
            else: put(w); time.sleep(.12); put('')
            time.sleep(float(a or .5)); pic()
finally:
    put('quit'); time.sleep(.3)
    try: p.wait(12)
    except subprocess.TimeoutExpired: p.kill()
o=Image.new('RGB',(640*4,360*-(-len(P)//4)))
for i,x in enumerate(P): o.paste(x,(640*(i%4),360*(i//4)))
o.save('build/runs/%s.png'%name)
