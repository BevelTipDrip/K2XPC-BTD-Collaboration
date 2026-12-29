import sys
try: 
    import kinds_time
except SystemExit: pass
import importlib.util,re
src=open('kinds_time.py').read().split('if __name__ != ')[0]; exec(src)
for tape in ('level2','tasks'):
    a=per(tape,False); b=per(tape,True); c=per(tape,True); R=[r for r in rows if r['tape']==tape]
    for i,r in enumerate(R):
        if i in b and min(b[i][0],c[i][0])>2.2: print(tape,i,r['job'],kind(r),r['cnt'],'translated',a.get(i),'native',b[i],c[i])
