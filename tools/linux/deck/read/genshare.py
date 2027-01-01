"""genshare.py RUN PERFREAD.py MS: samples of all threads (perfall.sh): what runs as translated SPU code, by program, and the copying, ms a frame (MS: processor time of one frame)"""
import sys,re,gzip,collections
n,names,MS=sys.argv[1],sys.argv[2],float(sys.argv[3]); src=open(names,encoding='utf-8').read(); sys.argv=[sys.argv[0],n]; exec(src[:src.index("th=collections.Counter()")])
g=collections.Counter(); lib=collections.Counter(); tot=0
for l in gzip.open('../captures/deck/%s.perf.gz'%n,'rt',errors='replace'):
    m=re.match(r'\s*(.+?)\s+(\d+)\s+([0-9a-f]+)\s+(.*?)\s*\((.*?)\)\s*$',l)
    if not m: continue
    c,t,ip,s,d=m.groups(); tot+=1; k=re.search(r'kz::gen_(\w+?)::',s)
    if k: g[k[1]]+=1
    if 'libc.so' in d: lib['SPU workers' if c.startswith('SPURS 20064') else 'sound worker' if c.startswith('SPURS') else c]+=1
print(n,'translated SPU code: %.2f ms a frame:'%(MS*sum(g.values())/tot),', '.join('%s %.2f'%(k,MS*v/tot) for k,v in g.most_common(14))); print('   system library (copying):',', '.join('%s %.2f'%(k,MS*v/tot) for k,v in lib.most_common(6)))
