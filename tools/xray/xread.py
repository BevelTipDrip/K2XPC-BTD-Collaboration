import sys,numpy as np,collections,pickle
d=open(sys.argv[1],'rb').read(); w,h,fmt,n=np.frombuffer(d,'<u4',4); o=16; X=np.frombuffer(d,np.dtype([('corners','<u4'),('tex','<u4',4),('size','<u4',4),('vb','<u4'),('vp','<u4'),('fp','<u4'),('probe','<u4'),('place','<u4')]),n,o); o+=int(n)*56
def bits(p): p=p.astype(np.uint32); return (p>>16&255)|(p&0xFF00)|((p&255)<<16)|(p&0xFF000000)
V=bits(np.frombuffer(d,'<u4',w*h,o)); o+=int(w)*int(h)*4; vid=V&2047; NEAR=.252; dist=lambda b: NEAR/np.maximum(1-(b>>11)/2097151.,1e-5); vd=np.where(vid>0,dist(V),1e5); H=[]
while o<len(d):
    i,c=np.frombuffer(d,'<u4',2,o); o+=8; q=np.frombuffer(d,'<u4',2*c,o).reshape(-1,2); o+=8*int(c); b=bits(q[:,1]); H.append((int(i),q[:,0].astype(int),dist(b)))
print('picture %dx%d, format %d; %d solid draws, %d hidden with something to show'%(w,h,fmt,n,len(H))); print('pixels without a solid draw: %.0f %%'%(100*(vid==0).mean()))
# cells as the culling has them: 512x288, farthest depth in each
cw,ch=512,288; cx=(np.arange(w)*cw//w); cy=(np.arange(h)*ch//h); far=np.zeros((ch,cw)); np.maximum.at(far,(np.repeat(cy,w),np.tile(cx,h)),vd)
rows=[]
for i,px,z in H:
    if not len(px): continue
    y,x=px//w,px%w; u=vid[px]; g=z-vd[px]; cover=collections.Counter(u.tolist()); top=cover.most_common(1)[0]; x0,x1,y0,y1=x.min(),x.max(),y.min(),y.max(); near=z.min()
    def rect(m): return bool((far[max(cy[y0]-m,0):cy[y1]+1+m,max(cx[x0]-m,0):cx[x1]+1+m]<near).all())
    cells=collections.defaultdict(lambda:1e9); 
    cc=cy[y]*cw+cx[x]; order=np.argsort(cc,kind='stable'); uq,st=np.unique(cc[order],return_index=True); mn=np.minimum.reduceat(z[order],st); shape=bool((far.ravel()[uq]<mn).all())
    rows.append(dict(i=i,px=len(px),near=near,mid=np.median(z),gap=np.median(g),gapmin=g.min(),top=top[0],share=top[1]/len(px),n=len([1 for v in cover.values() if v>=.05*len(px)]),box=(x0,y0,x1,y1),fill=len(px)/((x1-x0+1)*(y1-y0+1)),r0=rect(0),r1=rect(1),shape=shape,corners=int(X['corners'][i-1]),tex=int(X['tex'][i-1][0])))
pickle.dump((int(w),int(h),X,V,rows,[(i,p) for i,p,_ in H]),open('xray.pkl','wb'))
A=lambda k:np.array([r[k] for r in rows]); N=len(rows)
print('distance of the hidden ones, m: 10 %% %.0f, middle %.0f, 90 %% %.0f; how far behind what one sees, middle %.1f m, 10 %% %.2f, 90 %% %.0f'%(*np.percentile(A('mid'),(10,50,90)),np.median(A('gap')),*np.percentile(A('gap'),(10,90))))
for a,b in ((0,.3),(.3,1),(1,3),(3,10),(10,1e9)): m=(A('gap')>=a)&(A('gap')<b); print('   behind by %5.1f to %5.0f m: %3d draws, %6d triangles'%(a,min(b,9999),m.sum(),A('corners')[m].sum()//3))
print('covered by one single draw to at least 90 %%: %d; 50 to 90 %%: %d; by many: %d'%((A('share')>=.9).sum(),((A('share')<.9)&(A('share')>=.5)).sum(),(A('share')<.5).sum()))
print('would the culling have found it with a tight box and today\'s depth: no margin %d, one cell of margin %d; with its real shape %d of %d'%(A('r0').sum(),A('r1').sum(),A('shape').sum(),N))
c=collections.Counter(r['top'] for r in rows); print('what covers most of them (draw number: how many hidden draws it covers most, its distance, pixels it shows):'); area=np.bincount(vid,minlength=2048)
for t,k in c.most_common(12): m=vid==t; print('   draw %4d: %3d | %5.1f m | %6d pixels, %5d triangles, texture %08X %dx%d'%(t,k,np.median(vd[m]) if t else -1,area[t],X['corners'][t-1]//3 if t else 0,X['tex'][t-1][0] if t else 0,X['size'][t-1][0]>>16 if t else 0,X['size'][t-1][0]&65535 if t else 0))
hid=set(r['i'] for r in rows); seen=set(np.unique(vid).tolist())-{0}
for name in ('probe','place'):
    G=collections.defaultdict(list)
    for q in range(int(n)):
        if X[name][q]: G[int(X[name][q])].append(q+1)
    part=whole=alone=0
    for r in rows:
        g=G.get(int(X[name][r['i']-1]),[r['i']]); vis=[q for q in g if q in seen and q!=r['i']]; part+=bool(vis); whole+=not vis
    print('by %-5s: %d groups of draws; hidden draws whose group shows something elsewhere: %d; whose whole group is hidden: %d (in %d groups)'%(name,len(G),part,whole,len(set(int(X[name][r['i']-1]) for r in rows if not [q for q in G.get(int(X[name][r['i']-1]),[]) if q in seen]))))
W_=[r for r in rows if r['top'] and np.median(vd[vid==r['top']])<.4]; C_=[r for r in rows if r['top'] and .4<=np.median(vd[vid==r['top']])<4]; print('mostly covered by weapon and hands %d, by what stands within 4 m %d, by the rest %d'%(len(W_),len(C_),len(rows)-len(W_)-len(C_)))
