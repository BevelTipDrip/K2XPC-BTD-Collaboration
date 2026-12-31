import sys
p='<workspace>/spu-work/light/runtime/src/job_tapes.cpp'; s=open(p,encoding='utf-8').read(); d=sys.argv[1]
assert 'static int fuzz(' not in s
s=s.replace("int play(int argc, char** argv) {", open(d+'/fuzz.inc',encoding='utf-8').read()+"\nint play(int argc, char** argv) { if (getenv(\"FUZZ\")) return fuzz(argc, argv);",1).replace("#include <algorithm>","#include <algorithm>\n#include <bit>\n#include <random>",1)
s=s.replace('outside_put = x.ExceptionInformation[0] != 0;','outside_put = x.ExceptionInformation[0] != 0; static int said_; if (said_++ < 2) { void* bt[24]; const int n_ = CaptureStackBackTrace(0, 24, bt, nullptr); for (int q_ = 0; q_ < n_; q_++) printf(\" %llX\", (unsigned long long)((char*)bt[q_] - (char*)GetModuleHandleA(nullptr))); printf(\"\\\\n addr %llX g_mem %llX\\\\n\", x.ExceptionInformation[1], (unsigned long long)g_mem); } if (said_ < 3) printf("  at image + %llX\\n", (unsigned long long)((char*)x.ExceptionAddress - (char*)GetModuleHandleA(nullptr)));',1)
open(p,'w',encoding='utf-8',newline='\n').write(s)
