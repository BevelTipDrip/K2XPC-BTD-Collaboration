import re,os,subprocess,sys
W=r'<workspace>\spu-work\particles'; S=os.path.dirname(os.path.abspath(__file__)); B=W+r'\build\svc'
j=open(W+r'\runtime\src\job_tapes.cpp',encoding='utf-8').read()
j=j.replace('int play(int argc, char** argv) {','constexpr u32 LAST_ALL = 0xFFFFF00;\n#include "fuzz.inc"\n#include "storm.inc"\nint play(int argc, char** argv) {',1).replace('if (jobs.empty()) return 1;','if (jobs.empty()) return 1; if (getenv("KZ_FUZZ")) return fuzz(jobs); if (getenv("KZ_STORM")) return storm(jobs);',1)
j=j.replace('#include <unordered_set>','#include <unordered_set>\n#include <thread>\n#include <atomic>\n#include <set>\n#include <random>\n#include <bit>\nextern unsigned fz_batches, fz_exact;',1)
assert 's.us += least; s.first += first;' in j; j=j.replace('s.us += least; s.first += first;','s.us += least; s.first += first; if (getenv("KZ_PER")) printf("per %u %.3f %.3f\\n", s.jobs - 1, least, first);',1)
open(S+r'\job_tapes_fz.cpp','w',encoding='utf-8').write(j)
v=open(W+r'\runtime\src\particle_vertices.cpp',encoding='utf-8').read()
a='if (!Batch<Quick>(s).make(p, e)) again(s, p, e);'
assert v.count(a)==1
v=v.replace(a,'static const bool exact = getenv("KZ_EXACT") != nullptr; fz_batches++; if (exact || !Batch<Quick>(s).make(p, e)) { fz_exact++; again(s, p, e); }')
v=v.replace('namespace {','unsigned fz_batches, fz_exact;\nstruct FzEnd { ~FzEnd() { printf("%u of %u eights exact\\n", fz_exact, fz_batches); } } fz_end;\nnamespace {',1).replace('#include <cmath>','#include <cmath>\n#include <cstdio>\n#include <cstdlib>')
open(S+r'\particle_vertices_fz.cpp','w',encoding='utf-8').write(v)
if '--store' in sys.argv: exec(open(S+r'\store.py').read())
if '--prof2' in sys.argv: exec(open(S+r'\prof2.py').read())
if '--prof' in sys.argv: exec(open(S+r'\prof.py').read())
q=lambda t:subprocess.run(['ninja','-C',B,'-t','commands',t],capture_output=True,text=True).stdout.strip().split('\n')
al=q('kz2')
def one(name,out):
    c=[l for l in al if r'-- "<workspace>\spu-work\particles\runtime\src\%s.cpp"'%name in l][0]
    c=c.split(' -- ')[0]; c=re.sub(r'/Fo\S+','',c); c=c.replace('/showIncludes',''); c=re.sub(r'/Fd\S+','',c); c=re.sub(r' -c$','',c.strip())+' -w -I"%s" -I"%s" /Fo"%s\\%s.obj" -c -- "%s\\%s_fz.cpp"'%(W+r'\runtime\src',S,S,out,S,name)
    subprocess.run(c,check=True,cwd=B)
one('job_tapes','jt'); one('particle_vertices','pv')
l=al[-1]; l=l[l.index('lld-link.exe')+12:l.rindex('&&')]
for n,o in (('job_tapes','jt'),('particle_vertices','pv')):
    x=r'CMakeFiles\kz2.dir\runtime\src\%s.cpp.obj'%n; assert x in l; l=l.replace(x,'"%s\\%s.obj"'%(S,o))
F=S.replace('\\','/'); l=re.sub(r'/out:\S+',lambda m:'/out:"%s/build/svc/kz2.exe"'%F,l); l=re.sub(r'/implib:\S+',lambda m:'/implib:"%s/x.lib"'%F,l); l=re.sub(r'/pdb:\S+',lambda m:'/pdb:"%s/x.pdb"'%F,l)
open(S+r'\l.rsp','w').write(l); sys.exit(subprocess.run([r'C:\PROGRA~2\MICROS~3\2022\BUILDT~1\VC\Tools\Llvm\x64\bin\lld-link.exe','@'+S+r'\l.rsp'],cwd=B).returncode)
