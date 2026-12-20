# flick.sh OUT: pictures of quick turns, from the hip and aimed, pistol and rifle
rm -rf build/runs/L1; (SHOT=4 EXE=$EXE sh build/runs/lk.sh L1 build/runs/uv 900 > /dev/null 2>&1 &); sleep 34; python build/runs/ks.py L1 $TEMP/q0.png enter .~4 enter .~3 enter .~3 enter .~20 > /dev/null 2>&1
python - "$1" <<'P'
import time,glob,sys
from PIL import Image
r='build/runs/L1/'
def put(s):
    for _ in range(50):
        try:open(r+'kbm.txt','w').write(s);return
        except OSError:time.sleep(.005)
def new():return sorted(glob.glob(r+'shots/*.bmp'))
P=[]
for hold in ('mouse1','mouse2 mouse1'):
    put(hold);time.sleep(1.2);n=len(new())
    for i in range(3):
        put(hold+' look/3500/0');time.sleep(.45);put(hold+' look/-3500/0');time.sleep(.45)
    put('');time.sleep(.3);f=new()[n:];k=max(1,len(f)//8);P+=f[::k][:8]
w=4;o=Image.new('RGB',(480*w,270*-(-len(P)//w)))
for i,x in enumerate(P):o.paste(Image.open(x).resize((480,270)),(480*(i%w),270*(i//w)))
o.save(sys.argv[1])
P
echo quit > build/runs/L1/kbm.txt; sleep 3
