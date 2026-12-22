# gatetry.py RUN [CHECKPNT.DAT]: GitHub issue 43: loads the "bridge cleared" checkpoint again and again (booth.py made it), each time with the player doing something else, and prints how long after "Clear the bridge" the marker for the gate comes, and how close to the player Rico passed. TRIES=a,b picks.
import sys,time,os,re,shutil; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..')); import lua
r=sys.argv[1]; sv='build/runs/%s/userdata/dev_hdd0/home/00000001/savedata/BCES00081-KILLZONE2/CHECKPNT.DAT'%r
if len(sys.argv)>2: shutil.copy(sys.argv[2],sv)
def put(s): open('build/runs/%s/kbm.txt'%r,'w').write(s)
Q='local s="" for i,m in pairs(gStateMachines or {}) do if m.name=="Section1" then s=tostring(m.currentStateID) end end return s.." "..tostring(gTextStatus).." "..tostring(gRico and gRico:GetDistanceToMarker("M_KICK_DOOR")).." "..tostring(gRico and gRico:GetDistanceToPlayer()).." "..tostring(GetPlayer() and GetPlayer():GetDistanceToMarker("M_KICK_DOOR")).." "..tostring(gRico and gRico:GetAIAreaName())'
T={'stay':[(0,'')],
   'door':[(0,'goto/138.3/77.6'),(1.5,'')],                                   # stands in the doorway, Rico inside
   'steps':[(0,'goto/138.5/79 space'),(1.5,'goto/138.8/82'),(3,'')],            # at the foot of the steps
   'gate':[(0,'goto/138.5/79'),(1.2,'goto/138.8/84'),(2.6,'goto/141.4/98'),(6,'')], # ahead to the gate, as in the video
   'shoot':[(0,'goto/138.5/79'),(1.2,'goto/138.8/84'),(2.6,'face/141/98 fire'),(4,''),(5,'face/125/100 fire'),(7,'goto/141.4/98'),(10,'')]}
for name in os.environ.get('TRIES','stay,door,steps,gate,shoot').split(','):
    put(''); lua.run(r,'gGame:LoadSaveGame() return 1'); time.sleep(1.2); t0=time.time(); steps=list(T[name]); clear=None; last=None; near=99; a=''
    while time.time()-t0<float(os.environ.get('LIMIT','45')):
        t=time.time()-t0
        while steps and t>=steps[0][0]: put(steps.pop(0)[1])
        a=lua.run(r,Q) or ''; f=a.split()
        if 'BridgeClear' in a and clear is None: clear=t
        try: near=min(near,float(f[3])); last=f
        except (IndexError,ValueError): pass
        if 'GoDown' in a: break
        time.sleep(.25)
    print(r,'%-6s'%name,'tick at %s, %s'%('%.1f'%clear if clear else None,'MARKER %.1f s after it'%(t-(clear or 0)) if 'GoDown' in a else 'NO MARKER, last: '+a),'nearest %.1f'%near,'me-gate',last and last[4][:5],flush=True)
put('')
