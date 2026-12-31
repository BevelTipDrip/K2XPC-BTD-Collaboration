# freq.sh SECONDS: all cores 20 times a second (what the driver says now, and the average since the last look), and the cycles the game's threads really ran
S=$1; for i in $(seq 1 120); do P=$(pgrep -x K2XPC | head -1); [ -n "$P" ] && break; sleep 0.5; done; [ -n "$P" ] || { echo "no game"; exit; }; sleep 48
python3 - "$S" <<'P' &
import sys,time,glob,statistics as st
S=float(sys.argv[1]); C=sorted(glob.glob('/sys/devices/system/cpu/cpu[0-9]*/cpufreq'),key=lambda p:int(p.split('cpu')[-2].strip('/'))); rd=lambda p:int(open(p).read())//1000
def stat(): return [list(map(int,l.split()[1:9])) for l in open('/proc/stat') if l.startswith('cpu') and l[3].isdigit()]
a=stat(); t=time.time(); cur=[[] for _ in C]; avg=[[] for _ in C]
while time.time()-t<S:
    for i,p in enumerate(C): cur[i].append(rd(p+'/scaling_cur_freq')); avg[i].append(rd(p+'/cpuinfo_avg_freq'))
    time.sleep(0.05)
b=stat(); busy=[100*(1-((y[3]+y[4])-(x[3]+x[4]))/max(1,sum(y)-sum(x))) for x,y in zip(a,b)]
q=lambda v,f:sorted(v)[int(f*(len(v)-1))]
print('looks per core:',len(cur[0]))
for i in range(len(C)): print('core %d busy %3.0f %% | now: p5 %4d middle %4d p95 %4d longest %4d | average: p5 %4d middle %4d p95 %4d max %4d | over 2500: %3.0f %%'%(i,busy[i],q(cur[i],.05),q(cur[i],.5),q(cur[i],.95),max(cur[i]),q(avg[i],.05),q(avg[i],.5),q(avg[i],.95),max(avg[i]),100*sum(x>2500 for x in avg[i])/len(avg[i])))
P
perf stat -p $P -x '|' -e cycles:u,task-clock:u,user_time -- sleep "$S" 2>&1 | cut -d'|' -f1-3; perf stat --per-thread -p $P -x '|' -e cycles:u,task-clock:u -- sleep 5 2>&1 | grep '|' | cut -d'|' -f1,2,4 | sort -t'|' -k2 -rn | head -24; wait
