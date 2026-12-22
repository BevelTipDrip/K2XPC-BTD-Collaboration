# trophyfps.py NAME: does a trophy's pop-up cost frame time? Corinth Sands in a real window (the pop-up is only drawn there; it opens without taking the focus), standing still, no frame limit. Six trophies are completed
# 7.5 s apart. Compares the frames with a pop-up on the screen with those between, and looks at the moments of completing, uploading and leaving. H (1440), EXE, SAVE; COUNTER=1: with the FPS counter.
import os,sys,time,subprocess,shutil,re,glob
import numpy as np
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
name=sys.argv[1]; r='build/runs/'+name; shutil.rmtree(r,ignore_errors=True); os.makedirs(r+'/shots'); os.makedirs(r+'/userdata')
S=os.environ.get('SAVE','build/runs/usr'); shutil.copytree(S+'/userdata/dev_hdd0',r+'/userdata/dev_hdd0'); [shutil.copy(x,r+'/userdata') for x in glob.glob(S+'/*.txt')] # SAVE: another save, with its settings
cache=os.environ.get('CACHE','build/cache_svc')
env=dict(os.environ,KZ_FAST_START='1',KZ_GPU_CACHE=cache,KZ_HEIGHT=os.environ.get('H','1440'),KZ_FPS=os.environ.get('FPS','-1'),KZ_MUTE='1',KZ_FRAMES=r+'/frames.ft',
         KZ_KBM_LIVE=r+'/kbm.txt',KZ_KBM_LOG='1',KZ_LOG_TIME='1',KZ_SHOT=os.environ.get('SHOT','0'),KZ_SHOT_DIR=r+'/shots')
marks={}
open(r+'/userdata/port_settings.txt','w').write('display 0\nresolution %s\nfps -1\ncounter %s\ntrophies %s\n'%(os.environ.get('H','1440'),os.environ.get('COUNTER','0'),os.environ.get('TROPHIES','1')))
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
time.sleep(3); T=[]; ids=[2,3,4,5,6,7]
for k in ids: T.append(time.perf_counter_ns()/1e6); put('trophy/%d'%k); time.sleep(7.5)
put('quit')
try: p.wait(20)
except subprocess.TimeoutExpired: p.kill()
t=np.fromfile(r+'/frames.ft',dtype='<u8')/1e6; e=t[1:]; d=np.diff(t); L=text(); n=len(re.findall('trophy pop-up',L)); print('pop-ups shown:',n)
def say(w,m): x=d[m]; print('%-34s %5d frames  mean %.3f ms  median %.3f  99%% %.2f  longest %.2f'%(w,len(x),x.mean(),np.median(x),np.percentile(x,99),x.max()))
on=np.zeros(len(d),bool); off=on.copy(); start=on.copy()
for a in T: on|=(e>a+500)&(e<a+5300); off|=(e>a+6100)&(e<a+7400); start|=(e>a-20)&(e<a+400)
say('no pop-up',off); say('pop-up on the screen',on); say('completed, painted, sliding in',start)
q=(e>T[0]-50)&(e<T[-1]+7400); w=np.argsort(np.where(q,d,0))[-8:][::-1]; print('longest frames, ms after the trophy before them:',[(round(d[i],2),round(min((e[i]-a for a in T if e[i]>=a),default=-1))) for i in w])
