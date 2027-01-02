"""sounddiff.py A B [SECONDS]: what recording A plays and B does not (KZ_AUDIO_DUMP, <captures>/snd/NAME.f32, both of the same spot). The game's music is the same to the last bit in each run: it is found in B, laid over A and taken away.
What is left is listed: when, how long, how loud; short loud pieces are counted as pops. Writes the rest as wav to <captures>/snd/listen. Best with one kind of sound only (test/sound-begins: KZ_SOUND_ONLY=45F944, impacts).
Recordings are the game's: never into git. From kb/. Made 2027-01-02."""
import numpy as np,struct,json,sys,wave
R=48000
def whole(n): x=np.fromfile('../captures/snd/%s.f32'%n,'<f4'); return np.nan_to_num(x[:len(x)//8*8].reshape(-1,8))
A=sys.argv[1]; B=sys.argv[2]; G=int(sys.argv[3]) if len(sys.argv)>3 else 17; a,b=whole(A),whole(B); ka=len(a)-(G+2)*R; x=a[ka:ka+G*R,:2]
# where in B is the same music? by correlation of the middle 6 s, whole file searched
m=b[:,:2].mean(1); best=(0,0,0)
for at in range(2,G-7,6): # the same music in B: looked for with six seconds from several places, as a piece may be another one, or silent
    q=x[at*R:(at+6)*R].mean(1); q=q-q.mean(); N=1<<int(np.ceil(np.log2(len(m)+len(q)))); c=np.fft.irfft(np.fft.rfft(m,N)*np.conj(np.fft.rfft(q,N)),N)[:len(m)-len(q)]; s=int(np.argmax(c)); r=c[s]/np.sqrt((q**2).sum()*(m[s:s+len(q)]**2).sum()+1e-12)
    if r>best[0]: best=(r,s-(ka+at*R),at)
r,o,at=best; print('same music in %s %.3f s later in the file (found at %d s), likeness %.4f'%(B,o/R,at,r))
if r<.97: sys.exit('NOT COMPARABLE: %s and %s do not play the same music there; nothing counted'%(A,B))
lo=max(0,-(ka+o)); y=b[ka+o+lo:ka+o+G*R,:2]; x=x[lo:]; n=min(len(x),len(y)); D=x[:n]-y[:n]; G=n/R
def lev(v,k=240): e=np.sqrt((v[:len(v)//k*k].mean(1).reshape(-1,k)**2).mean(1)); return 20*np.log10(e+1e-7)
L=lev(D); print('left over by 5 ms: middle %.0f dB, music itself %.0f dB'%(np.median(L),np.median(lev(x))))
ev=[]; i=0
while i<len(L)-4:
    if L[i]>max(-45,np.median(L)+12) and L[i]>=L[max(0,i-8):i+40].max()-.01:
        j=i
        while j<len(L) and L[j]>L[i]-20: j+=1
        k=i
        while k>0 and L[k]>L[i]-20: k-=1
        ev.append((k*.005,i*.005,(j-k)*5,L[i])); i=j+20
    else: i+=1
print('%d pieces that only %s has: start s, loudest, length ms, dB:'%(len(ev),A),'  '.join('%.2f %.2f %d %.0f'%e for e in ev[:30]))
with wave.open('../captures/snd/listen/5-what-is-left-%s.wav'%A,'wb') as w: w.setnchannels(2); w.setsampwidth(2); w.setframerate(R); w.writeframes((np.clip(D*1.5,-1,1)*32767).astype('<i2').tobytes())
for t in (e[0] for e in ev[:6]):
    i=int(t*R); v=D[max(0,i-240):i+2400]; print('   at %.3f: left/right peak %.3f %.3f; first samples over 0.005:'%(t,*np.abs(v).max(0)),' '.join('%.3f'%z for z in v[np.argmax(np.abs(v).max(1)>.005):][:14,0]))
loud=[e for e in ev if e[3]>-33 and e[2]<=60]; rest=[e for e in ev if e not in loud]; print('SUM %-9s loud short pops %d in %.0f s (%.0f a minute), loudness %s dB, length %s ms; quiet impacts %d'%(A,len(loud),G,60*len(loud)/G,'%.0f to %.0f'%(min(e[3] for e in loud),max(e[3] for e in loud)) if loud else '-','%.0f to %.0f'%(min(e[2] for e in loud),max(e[2] for e in loud)) if loud else '-',len(rest)))
