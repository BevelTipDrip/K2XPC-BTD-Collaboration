# lua.py RUN "SCRIPT" ..: runs lines of script inside a running section.py game (start it with KZ_LUA_LIVE=build/runs/RUN/lua.txt) and prints what they return. A line ends with "return X"; join several values with "..".
import sys,time,re
def run(name,text,limit=5):
    r='build/runs/%s/'%name; log=lambda:re.findall(r'lua: (.*)',open(r+'log.txt',errors='ignore').read()); n=len(log())
    for _ in range(200):
        try: open(r+'lua.txt','w',newline='\n').write(text.replace('\n',' ')+'\n'); break
        except OSError: time.sleep(.01)
    t=time.time()
    while time.time()-t<limit:
        L=log()
        if len(L)>n: return L[n]
        time.sleep(.03)
if __name__=='__main__':
    for a in sys.argv[2:]: print(run(sys.argv[1],a))
