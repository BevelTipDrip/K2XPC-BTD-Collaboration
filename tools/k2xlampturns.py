"""k2xlampturns.py RUN ..: runs of feature/lamp-maps (KZ_LAMP_TURNS), each a path without ending (../captures/auto/NAME or ../captures/deck/NAME): neighbouring turns with the repeated lamp draws left out against as it was: frame, card, draw(); and the lows. In kb; needs KZ_PACE_LOG. Made 2027-01-02."""
import re,sys,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); D=[]; FA=[];FC=[]
for n in sys.argv[1:]:
    t=open(n+'.log',errors='replace').read(); m=re.search(r'KZ_LAMP_TURNS: from (\d+) on, ([\d.]+) s each, first (as it was|changed)',t); o,T,first=int(m[1]),float(m[2])*1e9,m[3]=='changed'
    R=[(int(a),b=='changed',int(c),*map(float,(d,e,f)),int(g),int(h)) for a,b,c,d,e,f,g,h in re.findall(r'KZ_LAMP_TURNS: turn (\d+) (as it was|changed): (\d+) frames, ([\d.]+) ms each, card ([\d.]+) ms, in draw\(\) ([\d.]+) ms, lamp draws (\d+), left out (\d+)',t)]
    L=re.search(r'route: \d+ places, \d+ keys, ([\d.]+) s',t); raw=open(n+'.pace','rb').read(); r=np.frombuffer(raw[:len(raw)//48*48],ROW); c=np.sort(r[r['kind']==1]['v'][:,3].astype('i8')); d=np.diff(c)/1e6; at=c[1:]; k=((at-o)//T).astype('i8'); ok=(at>o)&((at-o)%T>5e8); ch=(k%2==1)!=first
    use=[x for x in R if x[1] and x[7]>1500]; lo,hi=min(x[0] for x in use)-1,max(x[0] for x in use); print(n.split('/')[-1],'turns with lamps: %d to %d'%(lo,hi)); S={x[0]:x for x in R}
    for x in use:
        for y in (x[0]-1,x[0]+1):
            if y in S: D.append([x[i]-S[y][i] for i in (3,4,5)]+[x[7]])
    w=ok&(k>=lo)&(k<=hi); FA+=d[w&~ch].tolist(); FC+=d[w&ch].tolist()
D=np.array(D); print('%d pairs of turns; left out %.0f draws a frame; difference: frame %+.2f ms, card %+.2f, in draw() %+.2f (middle of the pairs: %+.2f, %+.2f, %+.2f)'%(len(D),D[:,3].mean(),*D[:,:3].mean(0),*np.median(D[:,:3],0)))
for l,v in (('as it was',FA),('left out',FC)): v=np.array(v); print('   %-10s %5d frames, %.2f ms, 1 %% / 0.1 %% low %.0f / %.0f, longest %.1f'%(l,len(v),v.mean(),1000/np.percentile(v,99),1000/np.percentile(v,99.9),v.max()))
