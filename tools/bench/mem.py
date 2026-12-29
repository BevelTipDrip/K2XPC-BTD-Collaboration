# mem.py: reads and changes the guest memory of a test run (build/runs/NAME/pid.txt) from outside, for looking at the engine's objects without a build of its own. As a module: g = Guest(NAME); g.r32(a); g.f32(a); g.w32(a, v); g.wf(a, v); g.find(vtable)
import ctypes,struct,sys,os
from ctypes import wintypes as W
K=ctypes.WinDLL('kernel32',use_last_error=True)
class MBI(ctypes.Structure): _fields_=[('BaseAddress',ctypes.c_uint64),('AllocationBase',ctypes.c_uint64),('AllocationProtect',W.DWORD),('PartitionId',W.WORD),('RegionSize',ctypes.c_uint64),('State',W.DWORD),('Protect',W.DWORD),('Type',W.DWORD)]
K.OpenProcess.restype=ctypes.c_void_p; K.VirtualQueryEx.argtypes=[ctypes.c_void_p,ctypes.c_uint64,ctypes.POINTER(MBI),ctypes.c_size_t]
for f in (K.ReadProcessMemory,K.WriteProcessMemory): f.argtypes=[ctypes.c_void_p,ctypes.c_uint64,ctypes.c_void_p,ctypes.c_size_t,ctypes.POINTER(ctypes.c_size_t)]
class Guest:
    def __init__(s,name): # the log says where guest memory begins (KZ_KBM_LOG)
        s.pid=int(open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','build','runs',name,'pid.txt')).read()); s.h=K.OpenProcess(0x438,0,s.pid); assert s.h,'no such process'
        log=open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','build','runs',name,'log.txt'),errors='ignore').read(); s.base=int(log.split('guest memory at ')[1].split()[0],16)
    def regions(s,at,end=1<<47):
        m=MBI()
        while at<end and K.VirtualQueryEx(s.h,at,ctypes.byref(m),ctypes.sizeof(m)):
            if m.State==0x1000 and not m.Protect&0x101: yield m.BaseAddress,m.AllocationBase,m.RegionSize
            at=m.BaseAddress+m.RegionSize
    def raw(s,a,n):
        b=ctypes.create_string_buffer(n); k=ctypes.c_size_t(); return b.raw if K.ReadProcessMemory(s.h,a,b,n,ctypes.byref(k)) else b''
    def rd(s,a,n): return s.raw(s.base+a,n)
    def wr(s,a,d): k=ctypes.c_size_t(); assert K.WriteProcessMemory(s.h,s.base+a,d,len(d),ctypes.byref(k)),'write %X'%a
    def r32(s,a): b=s.rd(a,4); return struct.unpack('>I',b)[0] if b else 0
    def f32(s,a,n=1): b=s.rd(a,4*n); v=struct.unpack('>%df'%n,b) if b else (0,)*n; return v if n>1 else v[0]
    def w32(s,a,v): s.wr(a,struct.pack('>I',v&0xFFFFFFFF))
    def wf(s,a,v): s.wr(a,struct.pack('>f',v))
    def find(s,word,lo=0x1000000,hi=0xE0000000):
        p=struct.pack('>I',word); out=[]
        for b,_,n in s.regions(s.base+lo,s.base+hi):
            d=s.raw(b,n); i=d.find(p)
            while i>=0:
                if i%4==0: out.append(b+i-s.base)
                i=d.find(p,i+1)
        return out
