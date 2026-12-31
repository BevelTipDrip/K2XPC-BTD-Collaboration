# foldertest.py EXE NAME: CHOOSE FOLDER (GitHub K3XPC issue 61). Small data folders made of copies (hard links only among the copies), looked at from several chosen folders by the real launcher, off screen; prints what each one finds.
import os,subprocess,sys,shutil,time,re
G=r'C:\KILLZONE 2 ORGINAL ENGINE PC PORT'; R=G+r'\port\build\runs\i61'; T=R+r'\t'; S=R+r'\copies'; DISC=G+r'\Killzone 2  BCES00081\PS3_GAME'
def copy(a,b): os.makedirs(os.path.dirname(b),exist_ok=True); shutil.copy2(a,b)
def link(s,o,only=None):
    for d,_,f in os.walk(s):
        for x in f:
            q=os.path.relpath(os.path.join(d,x),s)
            if only and not re.search(only,q): continue
            os.makedirs(os.path.dirname(os.path.join(o,q)),exist_ok=True); os.link(os.path.join(d,x),os.path.join(o,q))
if not os.path.exists(R+r'\made'):
    copy(DISC+r'\PARAM.SFO',S+r'\disc\PS3_GAME\PARAM.SFO'); copy(DISC+r'\USRDIR\data_ps3.psarc',S+r'\disc\PS3_GAME\USRDIR\data_ps3.psarc')
    shutil.copytree(G+r'\BCES00081',S+r'\eu'); shutil.copytree(G+r'\BCUS98116',S+r'\us'); copy(G+r'\DLC FIles\BCES00081 DLC\USRDIR\dlc_1_data_ps3.psarc',S+r'\dlc\dlc_1_data_ps3.psarc')
    N,O=r'PARAM.SFO$|EBOOT.elf$',r'added_data|patch_data'; d,eu,us=S+r'\disc',S+r'\eu',S+r'\us'
    link(d,T+r'\ALL\Killzone 2'); link(eu,T+r'\ALL\Update 1.29',N); link(eu,T+r'\ALL\Update 1.28',O); link(S+r'\dlc',T+r'\ALL\DLC')
    link(d,T+r'\INSIDE\Killzone 2'); link(eu,T+r'\INSIDE\Killzone 2\BCES00081'); link(us,T+r'\INSIDE\BCUS98116'); link(d,T+r'\ALONE\Killzone 2')
    link(d,T+r'\HALF\Killzone 2'); link(eu,T+r'\HALF\Killzone 2\Update 1.29',N); link(eu,T+r'\HALF\Update 1.28',O)
    link(d,T+r'\DEEP\Killzone 2'); link(eu,T+r'\DEEP\more\patch'); link(d,T+r'\BOTH\Killzone 2'); link(us,T+r'\BOTH\BCUS98116'); link(eu,T+r'\BOTH\BCES00081')
    sfo=open(eu+r'\PARAM.SFO','rb').read().replace(b'BCES00081',b'BLES99999') # another PS3 game and its update beside it
    for p in (r'\ALIEN\Other game\PS3_GAME\PARAM.SFO',r'\ALIEN\BLES99999\PARAM.SFO'): os.makedirs(os.path.dirname(T+p),exist_ok=True); open(T+p,'wb').write(sfo)
    os.makedirs(T+r'\ALIEN\Other game\PS3_GAME\USRDIR'); os.makedirs(T+r'\ALIEN\BLES99999\USRDIR'); open(T+r'\ALIEN\BLES99999\USRDIR\EBOOT.BIN','wb').write(b'SCE\0'+bytes(5000)); link(d,T+r'\ALIEN\Killzone 2'); link(eu,T+r'\ALIEN\BCES00081')
    link(eu,T+r'\ISO\BCES00081'); open(T+r'\ISO\Killzone 2.iso','wb').write(bytes(1<<20)); os.makedirs(T+r'\EMPTY'); link(S+r'\dlc',T+r'\DEEP\packs\BCES00081 DLC\USRDIR'); open(R+r'\made','w').close()
C=[('the folder of all',r'\ALL'),('the game',r'\ALL\Killzone 2'),('the game, / at end','\\ALL\\Killzone 2\\'),('PS3_GAME',r'\ALL\Killzone 2\PS3_GAME'),('its USRDIR',r'\ALL\Killzone 2\PS3_GAME\USRDIR'),('update 1.29',r'\ALL\Update 1.29'),('update 1.29 USRDIR',r'\ALL\Update 1.29\USRDIR'),('update 1.28',r'\ALL\Update 1.28'),('DLC',r'\ALL\DLC'),('update in the game',r'\INSIDE\Killzone 2'),('half in, half beside',r'\HALF\Killzone 2'),('no update at all',r'\ALONE\Killzone 2'),('update 2 deep',r'\DEEP\Killzone 2'),('both regions beside',r'\BOTH\Killzone 2'),('other games beside',r'\ALIEN\Killzone 2'),('update, .iso beside',r'\ISO\BCES00081'),('empty folder',r'\EMPTY'),('nothing chosen','')]
P=[]; W=R+'\\'+sys.argv[2]
for i,(n,p) in enumerate(C):
    I=W+r'\i%d'%i; shutil.rmtree(I,ignore_errors=True); shutil.copytree(G+r'\port\build\release\K2XPC',I,ignore=shutil.ignore_patterns('toolchain')); shutil.copy(sys.argv[1],I+r'\K2XPC.exe')
    if p: open(I+r'\k2xpc.cfg','w',encoding='utf-8').write('scan_folder '+T+p+'\n')
    P.append(subprocess.Popen([I+r'\K2XPC.exe'],cwd=I,env=dict(os.environ,KZ_NO_UPDATE='1',KZ_LAUNCHER_SHOTS=I+r'\shots',KZ_LAUNCHER_KEYS='11:esc'),creationflags=8)); time.sleep(.3)
for p in P:
    try: p.wait(30)
    except subprocess.TimeoutExpired: p.kill()
s=lambda q:q.replace(T+'\\','').replace('\\','/')
for i,(n,p) in enumerate(C):
    try: L=open(W+r'\i%d\userdata\k2xpc.log'%i,errors='replace').read()
    except OSError: print(n,'no log'); continue
    u=re.findall(r'update folder (.*?): (.*)',L); d=re.findall(r'map pack (\d): (.*)',L); m=re.search(r'combined in',L); c=W+r'\i%d\userdata\update'%i; src=set()
    if os.path.isdir(c):
        for g in os.listdir(c): src|={s(os.path.dirname(l.split('.psarc')[0].split('.elf')[0])).replace('/USRDIR','') for l in open(c+'\\'+g+r'\combined.txt',errors='replace').read().splitlines() if '.psarc' in l or '.elf' in l}
    print('%-21s updates: %s%s | packs %d%s%s'%(n,', '.join(s(x[0])+(' (1.29)' if "is 1.29's" in x[1] else '') for x in u) or 'NONE',' | put together from '+' + '.join(sorted(src)) if m else '',len(d),' | iso '+s(re.findall(r'launcher: iso (.*)',L)[0]) if 'launcher: iso' in L else '',' | FATAL' if 'FATAL' in L else ''))
