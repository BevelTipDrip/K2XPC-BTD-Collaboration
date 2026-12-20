# replaycmp.sh HEIGHT [ENV=..]: replays every capture in bug_reports and build/runs/caps with the reference build (build/ref) and the current one and compares the pictures
cd "$(dirname "$0")/../.."; H=$1; shift; T=build/runs/rcmp; mkdir -p $T/ref$H $T/new; bad=0; n=0; rm -f $T/new/*
for f in bug_reports/*.kzc build/runs/caps/*.kzc; do [ -f "$f" ] || continue; b=$(basename "$f" .kzc); ls $T/ref$H/${b}_* > /dev/null 2>&1 || build/ref/rsxreplay.exe "$f" --height $H --shot $T/ref$H/${b}_ > /dev/null 2>&1; env "$@" build/svc/rsxreplay.exe "$f" --height $H --shot $T/new/${b}_ > $T/out.txt 2>&1 || { echo "$b: $(grep -a 'FATAL\|ERROR\|validation errors' $T/out.txt | head -3)"; }; done
python - $T/ref$H $T/new <<'P'
import sys,glob,os,numpy as np,cv2
n=b=0
for p in sorted(glob.glob(sys.argv[1]+'/*.bmp')):
    q=sys.argv[2]+'/'+os.path.basename(p); n+=1
    if not os.path.exists(q): print('missing',q); b+=1; continue
    d=cv2.absdiff(cv2.imread(p),cv2.imread(q)); 
    if d.max(): b+=1; print('%-34s differs: max %d, %d pixels of %d'%(os.path.basename(p),d.max(),(d.max(2)>0).sum(),d.shape[0]*d.shape[1]))
print('%d pictures compared, %d differ'%(n,b))
P
