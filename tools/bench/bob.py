# bob.py RUN: head bob from KZ_CAM_LOG=1: for each stretch in which the player moves, how far the eye goes from its place on the body (cm: right, forward, up) and how far the view turns from the body's direction and pitch (degrees), peak to peak, and how often it goes up and down
import re,sys,math,numpy as np
t=open('build/runs/%s/log.txt'%sys.argv[1],errors='ignore').read()
B={}; F=[]
for l in t.split('\n'):
    m=re.search(r'\] (\d+) body \S+ alpha \S+ at (\S+) (\S+) (\S+) yaw (\S+),',l)
    if m: b=[float(x) for x in m.groups()]; continue
    m=re.search(r'\] (\d+) frame alpha \S+ yaw (\S+) pitch (\S+) mouse \S+ \S+, eye (\S+) (\S+) (\S+) .* roll (\S+) ',l)
    if m and 'b' in globals():
        f=[float(x) for x in m.groups()]
        if abs(f[0]-b[0])<20:
            y=math.radians(b[4]); dx,dy=f[3]-b[1],f[4]-b[2]; F.append((f[0],b[1],b[2],b[3],dx*math.cos(y)+dy*math.sin(y),-dx*math.sin(y)+dy*math.cos(y),f[5]-b[3],(f[1]-b[4]+180)%360-180,f[2],f[6]))
F=np.array(F); v=np.hypot(np.diff(F[:,1]),np.diff(F[:,2]))/np.maximum(np.diff(F[:,0]),1)*1000; v=np.convolve(v,np.ones(9)/9,'same'); ang=None; i=0
while i<len(v):
    j=i
    while j<len(v) and v[j]>.8: j+=1
    if j-i>40:
        a,b_=i,j
        s=F[a+12:b_-12]; k=len(s)//max(1,round(len(s)/70))
        for q in range(0,len(s)-k+1,k):
            w=s[q:q+k]; pp=w[:,4:].max(0)-w[:,4:].min(0); z=w[:,6]-np.poly1d(np.polyfit(w[:,0],w[:,6],1))(w[:,0]); c=(np.diff(np.sign(z))!=0).sum()/2/((w[-1,0]-w[0,0])/1000); d=math.degrees(math.atan2(w[-1,2]-w[0,2],w[-1,1]-w[0,1]))
            print('%6.1f s  %.1f m/s way %4.0f  eye right %.1f forward %.1f up %.1f cm   yaw %.2f pitch %.2f roll %.2f deg   %.1f per second'%((w[0,0]-F[0,0])/1000,np.mean(v[a+12+q:a+12+q+k]),d,*pp[:3]*100,*pp[3:],c))
    i=j+1
