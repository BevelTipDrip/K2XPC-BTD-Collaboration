# gate.py RUN [SECONDS] ["SCRIPT"]: Salamun Bridge after the checkpoint "bridge cleared" (bridge.py got there): loads that checkpoint, runs SCRIPT once inside it, and prints Rico's scene as it goes on, until the marker for the gate comes (GoDown). NOLOAD=1: only watches.
import sys,time,os; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..')); import lua
r=sys.argv[1]; limit=float(sys.argv[2]) if len(sys.argv)>2 else 40; extra=sys.argv[3] if len(sys.argv)>3 else ''
if not os.environ.get('NOLOAD'): lua.run(r,'gGame:LoadSaveGame() return "loading"'); time.sleep(1.5)
t0=time.time(); clear=None; n=0; last=None
while time.time()-t0<limit:
    a=lua.run(r,'local s="" for i,m in pairs(gStateMachines or {}) do if m.name=="Section1" then s=tostring(m.currentStateID) end end return s.." "..tostring(gTextStatus).." scene "..tostring(SB_SQU01 ~= nil).." rico-gate "..tostring(gRico and gRico:GetDistanceToMarker("M_KICK_DOOR")).." rico-me "..tostring(gRico and gRico:GetDistanceToPlayer()).." me-gate "..tostring(GetPlayer() and GetPlayer():GetDistanceToMarker("M_KICK_DOOR")).." area "..tostring(gRico and gRico:GetAIAreaName()).." dead "..tostring(gRico and IsDead(gRico))')
    t=time.time()-t0
    if a and 'BridgeClear' in a and clear is None: clear=t; print('%s BridgeClear at %.1f'%(r,t))
    if n%int(os.environ.get('EVERY','4'))==0 and a!=last: last=a; print('%s %5.1f %s'%(r,t,a),flush=True)
    n+=1
    if extra and a and a[:1] in '0123456789': lua.run(r,extra); extra=''
    if a and 'GoDown' in a: print('%s MARKER %.1f s after BridgeClear'%(r,t-(clear or t))); break
    time.sleep(.4)
else: print(r,'NO MARKER in %.0f s'%limit)
