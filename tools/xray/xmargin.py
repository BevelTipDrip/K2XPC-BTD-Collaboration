import pickle,numpy as np,collections
w,h,X,V,rows,H=pickle.load(open('xray.pkl','rb')); vid=V&2047; vd=np.where(vid>0,.252/np.maximum(1-(V>>11)/2097151.,1e-5),1e5); cw,ch=512,288; cx=np.arange(w)*cw//w; cy=np.arange(h)*ch//h
far=np.zeros((ch,cw)); np.maximum.at(far,(np.repeat(cy,w),np.tile(cx,h)),vd); nr=np.where(vd<.2805,1e9,vd); near=np.full((ch,cw),1e9); np.minimum.at(near,(np.repeat(cy,w),np.tile(cx,h)),nr)
arms=vd<.2805; ys,xs=np.nonzero(arms.reshape(h,w)); A=(cx[xs.min()],cx[xs.max()],cy[ys.min()],cy[ys.max()]) if len(xs) else None; print('weapon and hands: %.0f %% of the picture, cells %s'%(100*arms.mean(),tuple(int(q) for q in A)))
def test(r,walks,arm,base=1):
    x0,y0,x1,y1=r['box']; l,rr,t,b=cx[x0],cx[x1],cy[y0],cy[y1]
    def cov(m): return bool((far[max(t-m,0):b+1+m,max(l-m,0):rr+1+m]<r['near']).all())
    if not cov(base): return False
    k=base; own=near[max(t-k,0):b+1+k,max(l-k,0):rr+1+k].min(); s=walks/own
    if rr>=A[0] and l<=A[1] and b>=A[2] and t<=A[3]: s=max(s,arm)
    return cov(base+int(np.ceil(s))) if s>0 else True
W=5*.0097*512/(2*1.0913); med=np.array([np.median(vd[vid==r['top']]) for r in rows]); cat=np.where(med<.4,0,np.where(med<4,1,2)); names=('weapon and hands','within 4 m','farther')
print('with a tight box round what is really there; hidden draws found by the culling, of',[int((cat==c).sum()) for c in range(3)],names)
for lab,a in (('today: things may move at 5 m/s, weapon +4 cells',(W,4)),('nothing moves (KZ_HZB_MOVING=0), weapon +4',(0,4)),('nothing moves, weapon +1',(0,1)),('no margins but one cell',(0,0)),('not even that',(0,0,0))):
    q=np.array([test(r,*a) for r in rows]); print('   %-52s %3d of %d  %s'%(lab,q.sum(),len(rows),[int(q[cat==c].sum()) for c in range(3)]))
sz=np.array([(cx[r['box'][2]]-cx[r['box'][0]]+1)*(cy[r['box'][3]]-cy[r['box'][1]]+1) for r in rows]); print('size of the hidden ones in cells of the culling, middle by group:',[int(np.median(sz[cat==c])) for c in range(3)],'; how much of its rectangle each fills:',['%.0f %%'%(100*np.median([r['fill'] for r,c in zip(rows,cat) if c==k])) for k in range(3)])
