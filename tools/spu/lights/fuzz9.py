# fuzz9.py on|off : changed runs of elf09 / elf11 into job_tapes.cpp (never commit that)
import re,sys
p='<workspace>/spu-work/particles/runtime/src/job_tapes.cpp'; s=open(p,encoding='utf-8',newline='').read(); s=re.sub(r"/\*DBG\*/.*?/\*DBG\*/\n","",s,flags=re.S)
if sys.argv[1]=='on':
    C=open('<scratch>/agent-lights/fuzz9.inc',encoding='utf-8').read()
    a="int play(int argc, char** argv) {"; assert s.count(a)==1; s=s.replace(a,"/*DBG*/\n"+C+"/*DBG*/\n"+a)
    s="/*DBG*/\n#include \"lists.h\"\n#include <kz/spu_ops.h>\n/*DBG*/\n"+s
    b="    static const bool cold = getenv(\"KZ_TAPE_COLD\")"; assert s.count(b)==1
    s=s.replace(b,"/*DBG*/ if (const char* e = getenv(\"TAPE_FUZZ\")) return fuzz(const_cast<std::vector<Job>&>(jobs), stage, (u32)atoi(e)); /*DBG*/\n"+b)
open(p,'w',encoding='utf-8',newline='').write(s)
