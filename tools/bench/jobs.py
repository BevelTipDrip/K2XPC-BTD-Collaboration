import re,collections,sys
t=open(sys.argv[1],errors='replace').read().split('\n== ');print(t[0]);M={}
for b in t[1:]:
    if not b.startswith('SPURS 2005CA80'):continue
    sec='run'
    for l in b.split('\n')[1:]:
        if l.startswith('   run'):sec='run';continue
        if l.startswith('  wait'):sec='wait';continue
        p=l.split(None,2)
        if len(p)<3:continue
        x=re.search(r'kz::gen_(\w+?)::f_(\w+)',p[2]);k=(sec+' '+(x.group(1) if x else p[2][:70])) if sec=='run' else 'wait '+p[2][:70]
        M.setdefault(k,[0,0]);M[k][0]+=float(p[0])/5;M[k][1]+=float(p[1])/5
print(' all  while the queue waits')
for k,v in sorted(M.items(),key=lambda q:-q[1][1])[:32]:print('%5.1f %5.1f %s'%(*v,k))
