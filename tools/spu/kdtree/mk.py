# builds bin/K2XPC.exe: the checkout's kz2 (already built with ninja) with a job_tapes.cpp that has my hooks. The checkout is not changed. mk.py [NAME=FILE ..]: other files compiled in place of the checkout's
import re,subprocess,sys,os
S='<scratch>/kdtree'; R='<workspace>/spu-work/animation'; B=R+'/build/svc'
t=open(R+'/runtime/src/job_tapes.cpp',encoding='utf-8').read()
def rep(a,b):
    global t; assert t.count(a)==1,(a,t.count(a)); t=t.replace(a,b)
rep('// ---- without the game\n','// ---- without the game\n#include "'+S+'/local_a.inc"\n')
rep('j.program = kSpuPrograms[n];','j.program = cov_program(kSpuPrograms[n]);')
rep('int play(int argc, char** argv) {\n','} \n#include "'+S+'/local_b.inc"\nnamespace job_tapes { int play(int argc, char** argv) {\n')
rep('if (jobs.empty()) return 1; Stage* const stage = stage_new();','if (jobs.empty()) return 1; Stage* const stage = stage_new(); if (local(jobs, stage)) { cov_write(); return 0; }')
rep('tape_profile::report(); return 0;','tape_profile::report(); cov_write(); return 0;')
open(S+'/src/job_tapes.cpp','w',encoding='utf-8').write(t)
L=open(S+'/cmds.txt').read().split('\n'); k=[l for l in L if l.strip()][-1]
swap={'job_tapes':S+'/src/job_tapes.cpp'}; extra=[]; out='K2XPC.exe'; skip=False
for a in sys.argv[1:]:
    if a.startswith('-D'): extra.append(a)
    elif a.startswith('out='): out=a[4:]
    elif a=='link': skip=True
    else: n,f=a.split('='); swap[n]=f
rsp=open(B+'/CMakeFiles/kz2.rsp').read() if os.path.exists(B+'/CMakeFiles/kz2.rsp') else None
if rsp is None: 
    m=re.search(r'^build kz2\.exe kz2\.lib: \S+ (.*?) \|',open(B+'/build.ninja').read(),re.M); objs=m[1]; libs=re.search(r'build kz2\.exe.*?LINK_LIBRARIES = (.*?)\n',open(B+'/build.ninja').read(),re.S)[1]; rsp=objs.replace('$:',':').replace('$ ','?')+' '+libs
ps=[]; os.makedirs(os.path.dirname(S+'/bin/'+out),exist_ok=True)
for n,f in swap.items():
    c=[l for l in L if re.search(r'\\%s\.cpp"?\s*$'%n,l) and ' -c ' in l][0]; o=S+'/src/'+out.replace('/','_')+'.'+n+'.obj'
    c=re.sub(r'/Fo\S+','/Fo"'+o+'"',c); c=re.sub(r'/Fd\S+','',c); c=re.sub(r'/showIncludes','',c); c=re.sub(r' -- ".*$',lambda m:' '+' '.join(extra)+' "/clang:-iquote" "/clang:'+R+'/runtime/src" -- "'+f+'"',c)
    ps.append((n,subprocess.Popen(c,cwd=B,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)))
    a='CMakeFiles\\kz2.dir\\runtime\\src\\'+n+'.cpp.obj'; assert a in rsp,n; rsp=rsp.replace(a,'"'+o+'"')
for n,p in ps:
    q=p.communicate()[0]
    if p.returncode or 'error' in q: print(n,q[-3000:]); sys.exit(1)
open(S+'/src/'+out.replace('/','_')+'.rsp','w').write(rsp)
i=k.index('lld-link.exe')+len('lld-link.exe'); a=k[i:]; a=a[:a.rindex('&&')] if '&&' in a else a; a=a.rstrip().rstrip('"')
a=a.replace('@CMakeFiles\\kz2.rsp','@"'+S+'/src/'+out.replace('/','_')+'.rsp"'); a=re.sub(r'/out:\S+','/out:"'+S+'/bin/'+out+'"',a); a=re.sub(r'/implib:\S+','/implib:"'+S+'/src/x.lib"',a); a=re.sub(r'/pdb:\S+','/pdb:"'+S+'/bin/'+out[:-4]+'.pdb"',a)
r=subprocess.run('lld-link.exe '+a,cwd=B,capture_output=True,text=True); print('link',r.returncode,(r.stdout+r.stderr)[-1500:])
