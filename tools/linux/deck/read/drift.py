"""Do our handovers and the screen drift against each other?  py -3.14 drift.py RUN [RUN ..]
The rate of both, and where in the refresh the call lies, by ten seconds: a drift would be a steady walk through all 16.7 ms."""
import json,sys,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); T0=1000/60.003
for n in sys.argv[1:]:
    j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); s=j['stretches'][0]; a,b=s['from']/1e6,s['to']/1e6; S=np.sort(r[r['kind']==4]['v'][:,0].astype(np.int64))/1e6; S=S[(S>a)&(S<b)]; C=np.sort(r[r['kind']==1]['v'][:,3].astype(np.int64))/1e6; C=C[(C>a)&(C<b)]
    # the screen's own period: a line through the shown times by refresh number (gaps counted as whole refreshes)
    k=np.r_[0,np.cumsum(np.round(np.diff(S)/T0))]; T,o=np.polyfit(k,S,1); 
    for _ in range(3): e=S-(o+T*k); good=np.abs(e-np.median(e))<2; T,o=np.polyfit(k[good],S[good],1)
    e=S-(o+T*k); o+=np.percentile(e,3); kc=np.r_[0,np.cumsum(np.round(np.diff(C)/T0))]; Tc=np.polyfit(kc,C,1)[0]; ph=-((-(C-o))%T)
    w=[np.median(ph[(C>=x)&(C<x+1e4)]) for x in np.arange(a,b-5e3,1e4)]; iq=[np.subtract(*np.percentile(ph[(C>=x)&(C<x+1e4)],[90,10])) for x in np.arange(a,b-5e3,1e4)]
    print('== %s: the screen %.4f ms (%.4f Hz), our calls %.4f ms (%.4f Hz): %.2f ms a minute apart'%(n,T,1000/T,Tc,1000/Tc,(Tc-T)*60/T*1000)); print('   ms before the refresh, by ten seconds:',' '.join('%.1f'%-x for x in w)); print('   spread within ten seconds (10 to 90 %%): middle %.1f ms'%np.median(iq))
