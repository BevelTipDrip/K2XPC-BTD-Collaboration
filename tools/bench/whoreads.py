# whoreads.py RUN ADDR [w] [SECONDS]: which functions read or write (w: only write) the guest word at ADDR (hex) in a test run started by section.py: a hardware watchpoint set by a debugger from outside, for a few seconds. The game keeps running afterwards.
import sys,time,ctypes,struct,subprocess,collections,os; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from mem import Guest,K
from ctypes import wintypes as W
name,addr=sys.argv[1],int(sys.argv[2],16); wr='w' in sys.argv[3:]; sec=next((float(x) for x in sys.argv[3:] if x!='w'),2.0); g=Guest(name); host=g.base+addr
K.OpenThread.restype=ctypes.c_void_p; K.GetThreadContext.argtypes=K.SetThreadContext.argtypes=[ctypes.c_void_p,ctypes.c_void_p]; K.CloseHandle.argtypes=[ctypes.c_void_p]; K.SuspendThread.argtypes=K.ResumeThread.argtypes=[ctypes.c_void_p]
class Ctx: # CONTEXT, 1232 bytes, 16-aligned: ContextFlags +48, Dr0 +72, Dr6 +104, Dr7 +112, Rip +248
    def __init__(s): s.b=ctypes.create_string_buffer(1232+16); s.p=(ctypes.addressof(s.b)+15)&~15
    def get(s,h,f): struct.pack_into('<I',s.b,s.p-ctypes.addressof(s.b)+48,0x100000|f); return K.GetThreadContext(h,s.p)
    def q(s,o): return struct.unpack_from('<Q',s.b,s.p-ctypes.addressof(s.b)+o)[0]
    def w(s,o,v): struct.pack_into('<Q',s.b,s.p-ctypes.addressof(s.b)+o,v)
def arm(tid,on):
    h=K.OpenThread(0x5A,0,tid)
    if not h: return
    c=Ctx(); K.SuspendThread(h)
    if c.get(h,0x10): c.w(72,host if on else 0); c.w(104,0); c.w(112,(1|(1 if wr else 3)<<16|3<<18) if on else 0); K.SetThreadContext(h,c.p)
    K.ResumeThread(h); K.CloseHandle(h)
assert K.DebugActiveProcess(g.pid),'cannot attach'; K.DebugSetProcessKillOnExit(0)
ev=ctypes.create_string_buffer(256); hits=collections.Counter(); threads=set(); mods={}; end=time.time()+sec; off=False
while True:
    if not K.WaitForDebugEvent(ev,200):
        if time.time()>end: break
        continue
    code,pid,tid=struct.unpack_from('<III',ev,0); how=0x10002
    if code in (2,3): threads.add(tid); arm(tid,True) if not off else None
    if code==3: mods[struct.unpack_from('<Q',ev,16+24)[0]]='exe'
    if code==1:
        ex=struct.unpack_from('<I',ev,16)[0]
        if ex==0x80000004:
            h=K.OpenThread(0x5A,0,tid); c=Ctx()
            if h and c.get(h,0x11): hits[(c.q(248),tid)]+=1; c.w(104,0); K.SetThreadContext(h,c.p)
            K.CloseHandle(h)
        elif ex!=0x80000003: how=0x80010001
    K.ContinueDebugEvent(pid,tid,how)
    if time.time()>end and not off:
        off=True; [arm(t,False) for t in threads]; end=time.time()+.3
    if off and time.time()>end: break
K.DebugActiveProcessStop(g.pid)
P=ctypes.WinDLL('psapi'); P.EnumProcessModules.argtypes=[ctypes.c_void_p,ctypes.c_void_p,W.DWORD,ctypes.c_void_p]; P.GetModuleFileNameExW.argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_wchar_p,W.DWORD]
m=(ctypes.c_uint64*512)(); n=W.DWORD(); P.EnumProcessModules(g.h,m,ctypes.sizeof(m),ctypes.byref(n)); M=[]
for x in sorted(m[:n.value//8]): b=ctypes.create_unicode_buffer(400); P.GetModuleFileNameExW(g.h,x,b,400); M.append((x,b.value))
R=collections.Counter()
for (rip,t),k in hits.items():
    b,f=[q for q in M if q[0]<=rip][-1]; o=subprocess.run(['llvm-symbolizer','--obj='+f,'--relative-address','--no-inlines','0x%x'%(rip-b)],capture_output=True,text=True).stdout.split('\n'); R[(o[0],os.path.basename(f)+'+%x'%(rip-b),t)]+=k
for k,v in R.most_common(20): print(v,*k)
print(len(hits),'places')
