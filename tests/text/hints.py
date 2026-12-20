# hints.py ARCHIVE OUT: every text with a button picture in the language packages of the player's archive, the one that says to tilt the
# controller, and the sniper's "hold it steady" (Salamun Bridge, Visari Square: steady below, as in port_text.cpp); a line each: language, text with \n for line ends. Read only; the result stays in build/ (it is the game's text).
import sys,re,json; sys.path.insert(0,'tools/psarc'); from psarc import Psarc
TILT='Tilt the wireless controller|Inclinez la manette sans fil|Inclina il controller wireless|Wireless-Controller neigen|Inclina el mando inal|Kantel de draadloze controller|Inclina o Comando sem fios|controller|Kallista langatonta ohjainta|ndkontrollen|Porusz kontrolerem|handkontrollen|Наклоните б|を傾ける|기울이|傾斜'.split('|')
STEADY=[w.encode('utf-16-be') for w in json.loads('['+open('runtime/src/port_text.cpp',encoding='utf-8').read().split('static const std::wstring steady[] = { ')[1].split(' };')[0].replace('L"','"')+']')]
names='English French Italian German Spanish Dutch Portuguese Danish Finnish Norwegian Polish Swedish Russian Japanese Korean Chinese_Traditional'.split()
def around(b,at): # the text that holds this place. Before it stand its size in bytes (below 80 as it is, otherwise 81 and 16 bits), and its length (one byte, or FE and 16 bits)
    for k in range(at,max(at-2400,6),-2):
        n,h=b[k-1],1
        if b[k-3]==0xfe and k+2*(b[k-2]<<8|n)>at: n,h=b[k-2]<<8|n,3
        size=2*n+h; q=k-h
        if k+2*n>at and (b[q-1]==size if size<0x80 else b[q-3]==0x81 and (b[q-2]<<8|b[q-1])==size): return b[k:k+2*n].decode('utf-16-be','replace')
p=Psarc(sys.argv[1]); E={e.name.lower():e for e in p.entries if e.name}; out=open(sys.argv[2],'w',encoding='utf-8',newline='\n'); total=0
for l,n in enumerate(names):
    seen=set()
    for f in ('blood meridian.core','corinth river.core','the new sun.core','the cruiser.core','maelstra barrens.core','salamun bridge.core','visari square.core','ingame_singleplayer.core'):
        e=E.get(('LocalCachePS3/Lumps/%s/%s'%(n,f)).lower()); b=p.read(e)
        for s in STEADY:
            for m in re.finditer(re.escape(s),b): seen.add((f,s.decode('utf-16-be')))
        for w in ['[ICON group=']+([TILT[l]] if f[0]=='b' else []):
            for m in re.finditer(re.escape(w.encode('utf-16-be')),b):
                t=around(b,m.start())
                if t and (w[0]=='[' or '[' not in t) and len(t)<600 and (w[0]=='[' or len(t)<40): seen.add((f,t))
    for f,t in sorted(seen): out.write('%d\t%s\t%s\n'%(l,f,t.replace('\n','\\n'))); total+=1
print(total,'texts')
