# speech145.py RUN SECONDS ["script"]: in a running section.py game (KZ_LUA_LIVE) prints every change of the level's state machines and of the speech sequence. For issue 145.
import sys,time,os,re; sys.path.insert(0,'tools/bench'); import lua
n=sys.argv[1]; T=time.time(); last=''
S='local o="" for i=1,#gStateMachines do local m=gStateMachines[i] if m.name~="LightningSystem" and m.name~="SpeakerChatter" then o=o..tostring(m.name)..":"..tostring(m.currentStateID)..(m.speechID and "("..m.speechID..(m.said and " said" or "")..(m.soldier and "" or " nosoldier")..")" or "").." " end end local p=GetPlayer() return "text "..tostring(gTextStatus).." node "..tostring(StartNodeNumber).." done "..tostring(gCurrentSpeechSequence and StateMachine_IsDone(gCurrentSpeechSequence)).." queue "..tostring(#gSpeechSequenceQueue).." cur "..tostring(gCurrentSpeechSequence and gCurrentSpeechSequence.currentStateID).." | "..o'
if len(sys.argv)>3: print('>>',lua.run(n,sys.argv[3],5))
while time.time()-T<float(sys.argv[2]):
    F=re.findall('FATAL.*',open('build/runs/%s/log.txt'%n,errors='ignore').read())
    if F: print(F[0]); break
    s=lua.run(n,S,3) or ''
    if s!=last: print('%5.1f'%(time.time()-T),s,flush=True); last=s
    time.sleep(.3)
