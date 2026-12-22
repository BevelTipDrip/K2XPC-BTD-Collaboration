# booth.py RUN: for GitHub issue 43, in a run whose last checkpoint is "bridge cleared" (bridge.py got to 66337): loads it, holds the level's wait of 5 s, takes the player into the guard booth near the gate and Rico after them, and saves the checkpoint again, so both are in there as in the player's video. Then gate.py RUN.
import sys,time,os,re; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..')); import lua
r=sys.argv[1]
def put(s): open('build/runs/%s/kbm.txt'%r,'w').write(s)
def me(): return [float(x) for x in re.findall(r'\] me (\S+) (\S+) (\S+)',open('build/runs/%s/log.txt'%r,errors='ignore').read())[-1]]
lua.run(r,'gGame:LoadSaveGame() return "loading"'); time.sleep(1.2)
for k in range(8): # the links out of 66342 wait for kzGo
    a=lua.run(r,'local n=0 for i,m in pairs(gStateMachines or {}) do if m.name=="Section1" and m.currentStateID==66342 then for id,l in pairs(m.states[66342].links) do kzAdv=kzAdv or l.advance l.advance=function() return kzGo end n=n+1 end end end return "held "..n')
    if a and a!='held 0' and a.startswith('held'): break
    time.sleep(.3)
print(r,a); assert a and a.startswith('held') and a!='held 0'
lua.run(r,'GetPlayer():SetInvulnerable(true) GetPlayer():PlaceOnMarker("M_MOVE_NATKO_05") gRico:PlaceOnMarker("MS_BRIDGE_ISA_E1") return 1'); time.sleep(.4)
for k in range(4):
    put('goto/138.8/84'); time.sleep(1.6); put('goto/138.8/70'); time.sleep(1.2); put('goto/138.8/70 space'); time.sleep(.5); put('goto/138.4/70'); time.sleep(1.3); put(''); time.sleep(.9)
    p=me(); print(r,'player',p,flush=True)
    if p[1]<77: break
Q='return tostring(gTextStatus).." rico-me "..tostring(gRico:GetDistanceToPlayer())'; near=float(os.environ.get('NEAR','2.8'))
for k in range(40):
    a=lua.run(r,('gRico:CancelOrders() gRico:ClearAreaFilter() gRico:ClearAreaRestrictions() gRico:OrderEscort(GetPlayer():GetName(),"aggressive") ' if k%14==0 else '')+Q)
    if k%4==0: print(r,a,flush=True)
    if a and 'rico-me' in a and float(a.split('rico-me ')[1])<near: break
    time.sleep(.4)
print(r,a,lua.run(r,'for i,m in pairs(gStateMachines) do if m.name=="Section1" then for id,l in pairs(m.states[66342].links) do l.advance=kzAdv end end end gGame:CreateSaveGame() return "saved "..tostring(kzAdv)') # a function of ours is not kept in a save: without the level's own the state never ends)
