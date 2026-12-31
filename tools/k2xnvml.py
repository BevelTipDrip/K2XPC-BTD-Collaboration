# nv.py OUT: the card every 20 ms: watts, clocks, how busy, and what holds the clock back (NVML), until OUT.stop is there
import ctypes as C,sys,time,os,struct
n=C.WinDLL('C:/Windows/System32/nvml.dll'); n.nvmlInit_v2(); h=C.c_void_p(); n.nvmlDeviceGetHandleByIndex_v2(0,C.byref(h)); f=C.WinDLL('kernel32'); q=C.c_int64(); f.QueryPerformanceFrequency(C.byref(q)); Q=q.value
class U(C.Structure): _fields_=[('gpu',C.c_uint),('mem',C.c_uint)]
class V(C.Union): _fields_=[('d',C.c_double),('u',C.c_uint),('l',C.c_ulong),('q',C.c_ulonglong)]
class FV(C.Structure): _fields_=[('id',C.c_uint),('scope',C.c_uint),('t',C.c_longlong),('lat',C.c_longlong),('ty',C.c_int),('ret',C.c_int),('v',V)]
o=open(sys.argv[1],'w'); stop=sys.argv[1]+'.stop'; o.write('ns,watt,watt_instant,graphics_mhz,memory_mhz,busy,mem_busy,reasons\n'); k=0
while k<30000 and not os.path.exists(stop):
    p=C.c_uint(); g=C.c_uint(); m=C.c_uint(); u=U(); r=C.c_ulonglong(); n.nvmlDeviceGetPowerUsage(h,C.byref(p)); n.nvmlDeviceGetClockInfo(h,0,C.byref(g)); n.nvmlDeviceGetClockInfo(h,2,C.byref(m)); n.nvmlDeviceGetUtilizationRates(h,C.byref(u)); n.nvmlDeviceGetCurrentClocksEventReasons(h,C.byref(r))
    fv=FV(); fv.id=186; n.nvmlDeviceGetFieldValues(h,1,C.byref(fv)); f.QueryPerformanceCounter(C.byref(q)); o.write('%d,%.1f,%.1f,%d,%d,%d,%d,%x\n'%(q.value*1000000000//Q,p.value/1000,fv.v.u/1000 if fv.ret==0 else -1,g.value,m.value,u.gpu,u.mem,r.value)); k+=1; time.sleep(.02)
o.close()
