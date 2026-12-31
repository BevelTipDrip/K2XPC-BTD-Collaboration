import pickle,numpy as np
from PIL import Image,ImageDraw,ImageFont
w,h,X,V,rows,H=pickle.load(open('xray.pkl','rb')); vid=V&2047; vd=np.where(vid>0,.252/np.maximum(1-(V>>11)/2097151.,1e-5),1e5); P=dict(H); n=np.asarray(Image.open('xnorm_1.bmp').convert('RGB')).astype(float).reshape(-1,3)
med={r['i']:np.median(vd[vid==r['top']]) if r['top'] else 1e5 for r in rows}; F=ImageFont.truetype('arialbd.ttf',22); f=ImageFont.truetype('arial.ttf',20)
def cat(r): return 3 if r['gap']<.3 else 0 if med[r['i']]<.4 else 1 if med[r['i']]<4 else 2
C=np.array([(255,70,60),(255,170,30),(60,160,255),(70,230,110)],float); N=[0]*4; o=n*.42
order=sorted(rows,key=lambda r:-r['near'])
for r in order:
    c=cat(r); N[c]+=1; p=P[r['i']]; m=np.zeros((h+2,w+2),bool); m[p//w+1,p%w+1]=True; y,x=p//w+1,p%w+1; edge=~(m[y-1,x]&m[y+1,x]&m[y,x-1]&m[y,x+1]); o[p]=o[p]*.72+C[c]*.28; o[p[edge]]=C[c]
im=Image.fromarray(np.clip(o,0,255).astype(np.uint8).reshape(h,w,3)); L=Image.new('RGB',(w,h+150),(16,16,18)); L.paste(im,(0,0)); d=ImageDraw.Draw(L)
T=('covered mostly by the weapon and hands','covered mostly by the railing and the box (within 4 m)','covered mostly by buildings and walls farther away','directly behind or inside of what covers it (less than 0.3 m)')
d.text((20,h+10),'%d of %d solid draws cannot be seen. Their outlines, seen through everything in front:'%(len(rows),len(X)),fill=(255,255,255),font=F)
for k in range(4): x,y=20+(k%2)*960,h+48+(k//2)*46; d.rectangle((x,y,x+30,y+26),fill=tuple(int(q) for q in C[k])); d.text((x+42,y+1),'%d  %s'%(N[k],T[k]),fill=(235,235,235),font=f)
L.save('hidden-draws.png'); print(N,L.size)
# the largest single items: what covers how many
print('triangles in all hidden draws: %d of %d'%(sum(r['corners'] for r in rows)//3,int(X['corners'].sum())//3))
g=np.array([r['corners']//3 for r in rows]); print('triangles of a hidden draw: middle %d, 90 %% %d, most %d; in shown size under 100 pixels (of 1920x1080): %d'%(np.median(g),np.percentile(g,90),g.max(),sum(r['px']<100 for r in rows)))
