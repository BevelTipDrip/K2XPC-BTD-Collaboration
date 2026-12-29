# cruiser156.py RUN [SKIP]: in a running section.py game (mission 7, section 1, KZ_LUA_LIVE) goes through the bridge of The Cruiser as a player does: to Evelyn, the scene (SKIP=1: Enter skips it), then out; the Mall part streams in.
# Prints the script's steps and the game's FATAL line. For issue 156.
import sys,time,os,re; sys.path.insert(0,'tools/bench'); import lua
n=sys.argv[1]; skip=len(sys.argv)>2; r='build/runs/%s/'%n; T=time.time(); log=lambda:open(r+'log.txt',errors='ignore').read()
S='local b=mainflow.node2sm local p=GetPlayer() local function t(x) return p and p:IsInTrigger(x) and 1 or 0 end return "main "..tostring(mainflow.currentStateID).." bridge "..tostring(b and b.currentStateID).." area "..tostring(p and p:GetAIAreaName()).." pre "..t("T_PRE_BRIDGE").." br "..t("T_BRIDGE").." hint "..t("T_STREAM_MALL_HINT").." exit "..t("T_EXIT_BRIDGE_AREA").." load "..t("T_STREAM_MALL_LOAD").." in "..tostring(gModule:IsSectionStreamedIn("Section_Mall"))'
last=''
def dead():
    F=re.findall('FATAL.*',log())
    if F: print('%5.1f'%(time.time()-T),F[0],'\n',(re.findall('guest stack.*',log())+[''])[0][:150]); sys.exit(1)
def st():
    global last
    dead(); s=lua.run(n,S,3) or ''
    if s!=last: print('%5.1f'%(time.time()-T),s,flush=True); last=s
    return s
def go(m): lua.run(n,'GetPlayer():PlaceOnMarker("%s") return 1'%m)
def key(k): open(r+'kbm.txt','w').write(k); time.sleep(.15); open(r+'kbm.txt','w').write('')
def until(f,limit):
    t=time.time()
    while time.time()-t<limit:
        if f(st()): return True
        time.sleep(.5)
    return False
lua.run(n,'GetPlayer():SetInvulnerable(true) return 1'); until(lambda s:'bridge 59692' in s or 'bridge 5 ' in s,15); go('MS_EVELYN_BRIDGE'); until(lambda s:'bridge 5 ' in s,10); go('MS_TEMPLAR_BRIDGE'); until(lambda s:'bridge 59694' in s,15); b=len(log()); t=time.time()
while time.time()-t<150:
    dead(); s=st()
    if 'bridge 4 ' in s or 'bridge 10 ' in s: break
    if skip and 'a cut scene' in log()[b:]: skip=False; time.sleep(1); key('enter')
    time.sleep(.5)
for m in (['MS_ISA_BRIDGE_GUARD','MS_ISA_LIFT_TOP_1','MS_ISA_LIFT_TOP_2']*3):
    go(m); time.sleep(1.5)
    if 'in true' in st(): break
time.sleep(4); dead(); print('ended well', st())
