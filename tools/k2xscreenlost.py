"""Frame rate per FRAME RATE setting and screen rate in a log of the Steam Deck, undisturbed stretches of 300 frames only: k2xscreenlost.py LOG [first line after the loss]"""
import re,sys,collections
L=open(sys.argv[1],encoding='utf-8',errors='replace').read().splitlines()
LOST=int(sys.argv[2]) if len(sys.argv)>2 else 1<<60; fps='60'; cyc='?'; scr='?'; fol='?'; clean=True; R=collections.OrderedDict()
name={'0':'AUTO','-1':'UNCAPPED','-2':'HALF','-4':'CUSTOM'}
for i,l in enumerate(L,1):
    if m:=re.search(r'fps set to (-?\d+)',l): fps=m[1]; clean=False
    elif m:=re.search(r'new refresh cycle: ([\d.]+)ms',l): cyc='%.1f'%(1000/float(m[1])); clean=False
    elif m:=re.search(r'refreshes at ([\d.]+) Hz',l): scr=m[1]; clean=False
    elif 'frames keep to a timer' in l: fol='timer'; clean=False
    elif 'frames follow the screen' in l: fol='follow'; clean=False
    elif m:=re.search(r'last 300 frames: ([\d.]+) ms on average \(([\d.]+) fps\)',l):
        if clean: R.setdefault((('before' if i<LOST else 'AFTER'),name.get(fps,fps),'Deck says '+cyc,'found '+scr,fol),[]).append(float(m[2]))
        clean=True
for k,v in R.items():
    v=sorted(v); print('%-7s %-9s %-15s %-13s %-7s blocks %3d  fps median %5.1f  %5.1f..%5.1f'%(*k,len(v),v[len(v)//2],v[0],v[-1]))
print('found lines:',sum('refreshes at' in l for l in L),' given up lines:',sum('cannot be followed' in l for l in L))
