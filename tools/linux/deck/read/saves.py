"""The frames around each checkpoint in sessions on the PC: is one long there too?  From the log's times (KZ_LOG_TIME) or, without them, not at all."""
import glob,re,sys,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)])
for f in sys.argv[1:]:
    log=open(f+'.log','rb').read().decode('utf-8','replace'); flips=0; at=[]
    for l in log.splitlines():
        m=re.search(r'flip (\d+)$',l) or re.search(r'gpu: flip (\d+),',l)
        if m: flips=int(m[1])
        if 'SaveData Engine Thread' in l: at.append(flips)
    print(f.split('/')[-1],len(at),'saves, after flips',at[:12])
