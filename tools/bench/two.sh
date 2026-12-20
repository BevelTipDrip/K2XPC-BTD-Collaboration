cd "$(dirname "$0")/../.."; N=$1; shift; i=0; for g in "$@"; do i=$((i+1)); python build/runs/ks.py $N C:/Users/games/AppData/Local/Temp/q$i.png $g; done
python -c "
from PIL import Image
t='C:/Users/games/AppData/Local/Temp/';n=$i;a=[Image.open(t+'q%d.png'%k).resize((640,360)) for k in range(1,n+1)];w=3 if n>2 else n;o=Image.new('RGB',(640*w,360*-(-n//w)))
for k,x in enumerate(a):o.paste(x,(640*(k%w),360*(k//w)))
o.save(t+'s.png')"
