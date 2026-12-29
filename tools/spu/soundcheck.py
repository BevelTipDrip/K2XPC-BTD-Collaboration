"""The game's sound, recorded by KZ_AUDIO_DUMP=<folder>/snd/<name>.f32 (eight channels of floats, 48 kHz): level of each channel, of ten bands, clicks, gaps, over the last 45 s. For runs with and without the native sound programs.
    py -3.14 tools/spu/soundcheck.py <folder> <name> <name> ..
Recordings are the game's: never into git."""
import sys,os,numpy as np
S=sys.argv[1]
B=[60,120,250,500,1000,2000,4000,8000,16000,22000]
for n in sys.argv[2:]:
    p='%s/snd/%s.f32'%(S,n)
    if not os.path.exists(p): continue
    x=np.fromfile(p,'<f4'); x=x[:len(x)//8*8].reshape(-1,8)
    bad=(~np.isfinite(x)).sum(); x=np.nan_to_num(x); L=len(x)/48000
    y=x[int(max(0,L-45)*48000):]                       # the level, not the menus
    ch=np.sqrt((y**2).mean(0)); m=y[:,:2].mean(1)
    # clicks: a jump between two samples far above what is usual around it
    d=np.abs(np.diff(m)); k=480; w=d[:len(d)//k*k].reshape(-1,k); med=np.median(w,1)+1e-4; jump=(w.max(1)>40*med)&(w.max(1)>.05)
    zero=(np.abs(y[:len(y)//256*256]).reshape(-1,256*8).max(1)==0).mean()
    f=np.fft.rfftfreq(4096,1/48000); q=m[:len(m)//4096*4096].reshape(-1,4096)*np.hanning(4096); P=(np.abs(np.fft.rfft(q,axis=1))**2).mean(0)
    lev=[10*np.log10(P[(f>=a)&(f<b)].mean()+1e-12) for a,b in zip([20]+B[:-1],B)]
    print('%-8s %5.1f s  not numbers %d  peak %.2f  channels dB %s'%(n,L,bad,np.abs(y).max(),' '.join('%.0f'%(20*np.log10(c+1e-9)) for c in ch)))
    print('         clicks %d of %d windows  silent blocks %.1f %%  bands dB %s'%(jump.sum(),len(jump),100*zero,' '.join('%.0f'%v for v in lev)))
