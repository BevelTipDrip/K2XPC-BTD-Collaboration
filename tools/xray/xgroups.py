import pickle,numpy as np
exec(open(__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'xmargin.py')).read().split("med=np.array(")[0].replace("print(","(lambda *a,**k:None)("))
B=np.array([r['box'] for r in rows]); mx=(B[:,0]+B[:,2])/2; my=(B[:,1]+B[:,3])/2; gap=np.array([r['gap'] for r in rows]); D=np.array([r['mid'] for r in rows]); tri=np.array([r['corners']//3 for r in rows])
top=np.array([r['top'] for r in rows]); md=np.array([np.median(vd[vid==t]) if t else 1e5 for t in top]); edge=(B[:,0]<=1)|(B[:,2]>=w-2)|(B[:,1]<=1)|(B[:,3]>=h-2)
g=np.full(len(rows),'rest               ',object); g[(mx<330)&(my>270)&(my<730)&(D<200)&(gap>=.3)&(md>4)]='building at the left edge'; g[(md<.4)]='towers behind the pistol'; g[(md>=.4)&(md<4)]='behind railing and box'
t=(my>470)&(my<610)&(mx>690)&(mx<1030)&(gap>=.3)&(md>4); g[t]='tanks and posts, middle'; g[(gap<.3)&(md>4)]='set into what covers them'
W=5*.0097*512/(2*1.0913)
print('%-27s %5s %7s %9s %10s %9s | found with a tight box: today\'s margins, no movement, one cell only | touch the edge of the picture'%('group','draws','triang.','distance','behind','triangles each'))
for n in sorted(set(g),key=lambda n:-(g==n).sum()):
    m=g==n; R=[r for r,k in zip(rows,m) if k]; print('%-27s %5d %7d %6.0f m   %6.1f m   %5d       | %3d %3d %3d | %d'%(n,m.sum(),tri[m].sum(),np.median(D[m]),np.median(gap[m]),np.median(tri[m]),sum(test(r,W,4) for r in R),sum(test(r,0,4) for r in R),sum(test(r,0,0) for r in R),edge[m].sum()))
