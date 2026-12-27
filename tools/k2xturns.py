"""One run in which a test switch goes on and off every two seconds: both sides see the same fight. Frames of the 50 seconds of fire of a played route (route/NAME, from 18 s after its beginning), before the limiter.

    py -3.14 kb/tools/k2xturns.py RUN [RUN ...]        runs of k2xauto.py --views route/NAME; the switch: on while gcm_time_ns() / 2e9 is odd, as upstream tools/bench/turns.py has it

A run without the switch split the same way shows what the split itself makes (27 December 2026: 137 and 132 fps, nothing). Two runs of one route differ far more than that: 50 and 453 long frames with the same settings. Needs numpy.
"""
import sys,re,numpy as np
print('%-12s %-10s %6s %5s %5s %5s %7s %7s %10s'%('','','frames','avg','1%','0.1%','longest','change','>5.5ms /s'))
for n in sys.argv[1:]:
    t=np.fromfile('../captures/auto/%s.flips'%n,'<u8').astype(np.int64); L=open('../captures/auto/%s.log'%n,errors='replace').read(); a=float(re.search(r'(\d+) \[\d+\] route: \d+ places',L)[1])/1e3; first=float(re.search(r'(\d+) \[\d+\] gpu: flip 1,',L)[1])/1e3
    x=(t-t[0])/1e9+first; k=(x[1:]>=a+18)&(x[1:]<a+68); d=np.diff(t)/1e6; e=t[1:]; slot=(e//2000000000)%2; into=(e%2000000000)/1e6; ch=np.abs(np.r_[0,np.diff(d)])
    for v,name in ((0,'waits'),(1,'older count')):
        q=k&(slot==v)&(into>60); y=d[q]; print('%-12s %-11s %5d %5.0f %5.0f %5.0f %7.1f %7.2f %10.1f'%(n,name,len(y),1000/y.mean(),1000/np.percentile(y,99),1000/np.percentile(y,99.9),y.max(),np.percentile(ch[q],99),(y>5.5).sum()/(y.sum()/1e3)))
