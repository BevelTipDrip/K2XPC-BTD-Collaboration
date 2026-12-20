# latin.sh NAME [ENV..]: Corinth Sands at 1440p and 120 fps; short stick turns every 2.5 s from 50 s on, with the times logged (KZ_LATENCY)
cd "$(dirname "$0")/../.."; N=$1; shift; P="10:start,10.6:cross,15:cross,20:cross,25:cross,30:cross,35:cross"; for t in 50 52.5 55 57.5 60 62.5 65 67.5 70 72.5 75 77.5 80; do P="$P,$t:lookr~0.3"; [ -n "$AIM" ] && P="$P,$(awk "BEGIN{print $t-1.2}"):r3~0.15,$(awk "BEGIN{print $t+0.9}"):r3~0.15"; done; P="$P,90:quit"
env KZ_HEIGHT=1440 KZ_FPS=120 KZ_LATENCY=1 KZ_GPU_CACHE=build/cache_t "$@" timeout 120 bash build/runs/go.sh $N 0 0 0 "$P" 100 ${SAVE:-build/runs/usr} | head -1
python - $N <<'P'
import re,sys,bisect,statistics as st
L=open('build/runs/%s/log.txt'%sys.argv[1],errors='replace').read().splitlines()
I=[int(m[1]) for l in L for m in [re.search(r'lat input (\d+)',l)] if m]; C=[(int(m[1]),float(m[2])) for l in L for m in [re.search(r'lat cam (\d+) (\S+)',l)] if m]; F=[int(m[1]) for l in L for m in [re.search(r'lat flip (\d+)',l)] if m]
ct=[c for c,_ in C]; out=[]
for t in I:
    k=bisect.bisect_left(ct,t)
    if k<2 or k+200>len(C): continue
    base=C[k-1][1]
    for j in range(k,k+200):
        if abs(C[j][1]-base)>0.05: out.append((C[j][0]-t)/1e4); break
if out: print('stick seen by the game -> first frame that turns: median %.1f ms, min %.1f, max %.1f (%d turns)'%(st.median(out),min(out),max(out),len(out)))
turns=[]
for t in I:
    k=bisect.bisect_left(ct,t)
    if k<2 or k+400>len(C): continue
    a=C[k-1][1]; b=C[bisect.bisect_left(ct,t+12000000)][1]; d=(b-a+180)%360-180; turns.append(d)
if turns: print('each turn: median %.2f degrees (min %.2f, max %.2f)'%(st.median(turns),min(turns),max(turns)))
else: print('no turns found', len(I), len(C))
P
