"""watts.py SECONDS [EVERY_MS]: on the Deck: what the power goes to, from the driver's gpu_metrics: time (CLOCK_MONOTONIC ns), watts of all, of the processor's cores, of the graphics chip, of the rest; clocks of chip, memory and cores; why it is held back; busy share of each processor thread"""
import struct,sys,time
S=float(sys.argv[1]); E=float(sys.argv[2])/1000 if len(sys.argv)>2 else .05; F='/sys/class/drm/card0/device/gpu_metrics'
def one():
    b=open(F,'rb').read(); size,fr,cr=struct.unpack_from('<HBB',b); g=lambda o,n=1: struct.unpack_from('<%dH'%n,b,o)
    return fr,cr,b,dict(tg=g(4)[0]/100,all=g(40)[0]/1000,cpu=g(42)[0]/1000,soc=g(44)[0]/1000,gfx=g(46)[0]/1000,core=[x/1000 for x in g(48,8) if x!=65535],gclk=g(76)[0],uclk=g(80)[0],fclk=g(82)[0],cclk=g(88,8),thr=struct.unpack_from('<I',b,108)[0],ind=struct.unpack_from('<Q',b,120)[0] if len(b)>=128 else 0,act=g(28)[0]/100)
def stat(): return [list(map(int,l.split()[1:9])) for l in open('/proc/stat') if l.startswith('cpu') and l[3].isdigit()]
fr,cr,b,_=one(); print('# gpu_metrics v%d.%d, %d bytes'%(fr,cr,len(b)),flush=True); t=time.time(); a=stat()
while time.time()-t<S:
    _,_,_,m=one(); n=stat(); busy=sum((sum(y)-y[3]-y[4])-(sum(x)-x[3]-x[4]) for x,y in zip(a,n))/max(1,sum(sum(y)-sum(x) for x,y in zip(a,n)))*8; a=n
    print(time.monotonic_ns(),'%.2f %.2f %.2f %.2f %.2f %d %d %d %d %x %x %.2f %.0f'%(m['all'],m['cpu'],sum(m['core']),m['gfx'],m['soc'],m['gclk'],m['uclk'],m['fclk'],sum(m['cclk'][:4])/4,m['thr'],m['ind'],busy,m['tg']),flush=True); time.sleep(E)
