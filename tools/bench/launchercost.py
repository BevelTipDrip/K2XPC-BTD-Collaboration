# launchercost.py EXE [EXE ..]: what the launcher's window costs while nobody does anything (GitHub issues 51 and 53): processor time as a share of one core, and the graphics card's 3D engine,
# with the window in front, behind another window, and minimised. Each EXE runs from a folder of its own (build/runs/lcost) with hard links to the USA copy; one after the other, about 20 s each.
import os,sys,time,shutil,subprocess,ctypes
from ctypes import wintypes as w
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..')); u=ctypes.windll.user32; k=ctypes.windll.kernel32
u.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
def cpu(h):
    t=[ctypes.c_uint64() for _ in range(4)]; k.GetProcessTimes(int(h),*[ctypes.byref(x) for x in t]); return (t[2].value+t[3].value)/1e7
def window(pid):
    out=[]; F=ctypes.WINFUNCTYPE(ctypes.c_bool,w.HWND,w.LPARAM)
    def f(h,_):
        p=w.DWORD(); u.GetWindowThreadProcessId(h,ctypes.byref(p)); b=ctypes.create_unicode_buffer(64); u.GetClassNameW(h,b,64)
        if p.value==pid and b.value=='k2xpc_launcher': out.append(h)
        return True
    u.EnumWindows(F(f),0); return out[0] if out else None
def gpu(pid,n):
    c="$s=(Get-Counter '\\GPU Engine(pid_%d_*engtype_3D)\\Utilization Percentage' -SampleInterval 1 -MaxSamples %d -ErrorAction SilentlyContinue).CounterSamples; ($s|Measure-Object CookedValue -Sum).Sum/%d"%(pid,n,n)
    return subprocess.Popen(['powershell','-NoProfile','-Command',c],stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True)
def sample(p,s=5):
    g=gpu(p.pid,s-1); a=cpu(p._handle); t=time.time(); time.sleep(s); c=100*(cpu(p._handle)-a)/(time.time()-t); o=g.communicate()[0].strip().replace(',','.')
    return 'cpu %5.1f %% of a core, gpu %4.1f %%'%(c,float(o or 0))
for exe in sys.argv[1:]:
    r='build/runs/lcost'; shutil.rmtree(r,ignore_errors=True); d=r+'/UPDATE AND GAME DATA HERE'; os.makedirs(d+'/Game/PS3_GAME/USRDIR'); os.makedirs(d+'/Update/USRDIR/patch_data_ps3'); shutil.copy(exe,r+'/K2XPC.exe')
    D='../Killzone 2 BCUS98116/PS3_GAME/'; U='../BCUS98116/'
    for n in ('PARAM.SFO','ICON0.PNG','PIC1.PNG'): shutil.copy(D+n,d+'/Game/PS3_GAME/'+n)
    shutil.copy(U+'PARAM.SFO',d+'/Update'); [os.link(U+'USRDIR/'+n,d+'/Update/USRDIR/'+n) for n in ('EBOOT.elf','added_data_ps3.psarc')]; [os.link(U+'USRDIR/patch_data_ps3/'+n,d+'/Update/USRDIR/patch_data_ps3/'+n) for n in os.listdir(U+'USRDIR/patch_data_ps3')[:3]]
    p=subprocess.Popen([os.path.abspath(r+'/K2XPC.exe')],stdout=open(r+'/out.txt','wb'),stderr=subprocess.STDOUT,env=dict(os.environ,KZ_NO_UPDATE='1',KZ_LAUNCHER_COST='1')); time.sleep(3); h=window(p.pid)
    if not h: print(exe,'no window'); p.kill(); continue
    u.PostMessageW(h,6,1,0); print(exe); print('   in front   : %s'%sample(p),flush=True) # told that it is (WM_ACTIVATE): Windows does not always let a test take the front
    u.PostMessageW(h,6,0,0); time.sleep(.5); print('   not active : %s'%sample(p,4),flush=True)
    u.ShowWindow(h,6); time.sleep(.5); print('   minimised  : %s'%sample(p,4),flush=True)
    u.PostMessageW(h,0x10,0,0)
    try: p.wait(5)
    except subprocess.TimeoutExpired: p.kill()
    time.sleep(.3)
    for f in ('out.txt','userdata/k2xpc.log'):
        if os.path.exists(r+'/'+f): [print('  ',l.strip()[:150]) for l in open(r+'/'+f,errors='ignore') if 'launcher: cost' in l]
shutil.rmtree('build/runs/lcost',ignore_errors=True)
