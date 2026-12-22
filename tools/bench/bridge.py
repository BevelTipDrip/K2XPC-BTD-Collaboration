# bridge.py RUN [SECONDS]: Salamun Bridge, first section, driven through its script (section.py RUN 4 0 KZ_LUA_LIVE=build/runs/RUN/lua.txt must be running): walks the player from marker to marker as the mission
# asks for it (MODE=door: waits at the gate while Rico comes; MODE=nat: the last enemies are left to the squad; MODE=keep: the second nest's gunner cannot die, stops there, for booth.py), kills the enemies through the script and prints when each step of the mission is reached, up to the end of Rico's scene (GitHub issue 43); a few seconds later an ISA soldier opens the gate, E_BRIDGE_GATE:IsOpen().
import sys,time,os; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..')); import lua
r=sys.argv[1]; limit=float(sys.argv[2]) if len(sys.argv)>2 else 90; mode=os.environ.get('MODE','')
lua.run(r,'''function kzAlive(g) local n=0 if not g then return -1 end for i=0,g:GetSize()-1 do local m=g:GetMember(i) if m and not IsDead(m) then n=n+1 end end return n end
function kzKill(g) if not g then return end for i=g:GetSize()-1,0,-1 do local m=g:GetMember(i) if m and not IsDead(m) then m:SetInvulnerable(false) m:Kill() end end end
function kzKillE(e) if not e then return end for _,l in pairs({e.AISpawned,e.AIExternal}) do for i=1,getn(l) do local m=l[i] if m and not IsDead(m) then m:SetInvulnerable(false) m:Kill() end end end end return "ok"''')
lua.run(r,'''function kzState() for i,m in pairs(gStateMachines) do if m.name=="Section1" then return tostring(m.currentStateID) end end return "gone" end
function kzReport() return kzState().." "..tostring(gTextStatus).." soldiers "..tostring(SoldierCounter).." turrets "..tostring(AIEmitterIsDefeated(gHGH_Turret_01))..tostring(AIEmitterIsDefeated(gHGH_Turret_02)).." rico "..tostring(gRico:GetDistanceToMarker("M_KICK_DOOR")).." scene "..tostring(SB_SQU01).." me "..tostring(GetPlayer():GetDistanceToMarker("M_KICK_DOOR")).." gate open "..tostring(E_BRIDGE_GATE and E_BRIDGE_GATE.IsOpen and E_BRIDGE_GATE:IsOpen()) end return "ok"''')
KILL='pcall(kzKill,HGH_Bridge_Grenadiers) pcall(kzKill,HGH_Bridge_Support) for _,e in pairs({HGH_Assault_Emitter,HGH_SMG_Emitter,gHGH_Turret_01,gHGH_Turret_02}) do pcall(kzKillE,e) end ' # a group that is gone answers nil
GO={'66343':['MS_BRIDGE_ISA_B1','MS_BRIDGE_ISA_A1'],'71536':['MS_BRIDGE_ISA_A1','MS_BRIDGE_ISA_B1'],'8':['MS_BRIDGE_HGH_ASS_A2','M_MOVE_RICO_01','MS_BRIDGE_ISA_B3','MS_BRIDGE_HGH_ASS_A4','M_MOVE_RICO_03','MS_BRIDGE_ISA_B4'],'15':['MS_BRIDGE_ISA_B1','MS_BRIDGE_ISA_C1'],'11':['MS_BRIDGE_ISA_C1','MS_BRIDGE_ISA_D1'],'14':['MS_BRIDGE_ISA_D1','MS_BRIDGE_ISA_E1']}; k=0 # inside T_BRIDGE_01 to _06, entered from outside
t0=time.time(); was=None; since=0
while time.time()-t0<limit:
    a=lua.run(r,'GetPlayer():SetInvulnerable(true) return kzReport()')
    if not a: print(r,'no answer'); break
    s=a.split()[0]
    if s[0] not in '0123456789': print(r,a); break
    if s!=was: print('%s %5.1f  %s'%(r,time.time()-t0,a),flush=True); was=s; since=time.time()
    if s=='66339': break
    if s in GO: lua.run(r,'GetPlayer():PlaceOnMarker("%s") return 1'%GO[s][k%len(GO[s])]); k+=1
    if mode=='door' and s in ('66342','66337'): lua.run(r,'GetPlayer():PlaceOnMarker("M_KICK_DOOR") return 1')
    if mode=='keep' and s in ('11','12','14','18','71539','13'): lua.run(r,'for _,l in pairs({gHGH_Turret_02.AISpawned,gHGH_Turret_02.AIExternal}) do for i=1,getn(l) do if l[i] and not IsDead(l[i]) then l[i]:SetInvulnerable(true) end end end return 1')
    if mode=='keep' and s=='13': break
    if mode in ('nat','keep') and s in ('14','18','71539','13'): time.sleep(.4); continue
    if s in ('66343','71536','8','6','15','11','12','14','18','71539','13'): lua.run(r,KILL+'return 1')
    time.sleep(.4)
print('%s %5.1f  end: %s'%(r,time.time()-t0,lua.run(r,'return kzReport()')))
